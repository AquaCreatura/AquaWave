#include "AquaScheme.h"

#include "Window/AquaSchemeWindow.h"
#include "SchemeCatalog.h"
#include "SchemeSerializer.h"

#include "Arks/Interfaces/ark_interface.h"
#include "Database/AquaDatabase.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qmetaobject.h>
#include <QtCore/qtimer.h>
#include <QtWidgets/qdialog.h>
#include <QtWidgets/qfiledialog.h>
#include <QtWidgets/qmessagebox.h>

#include <vector>
#include <utility>

namespace scheme
{
	AquaScheme::AquaScheme(ShipStorage* storage, QWidget* owner, QObject* parent)
		: QObject(parent)
		, storage_(storage)
		, owner_(owner)
	{
	}

	AquaScheme::~AquaScheme() = default;

	void AquaScheme::Initialize()
	{
		aqua::AquaDatabase& database = aqua::AquaDatabase::Instance();
		database.Initialize();

		const QString current = database.GetCurrentScheme();
		if (!current.isEmpty() && QFile::exists(current) && OpenScheme(current))
			return;

		// Fall back to the auto-saved working scheme, then a default scheme file
		// in the writable scheme directory, otherwise start from a brand new
		// (unsaved) default scheme.
		const QString working = aqua::SchemeDirectory() + QStringLiteral("/current.json");
		if (QFile::exists(working) && OpenScheme(working))
			return;

		const QString fallback = aqua::SchemeDirectory() + QStringLiteral("/scheme.json");
		if (QFile::exists(fallback) && OpenScheme(fallback))
			return;

		NewScheme();
	}

	bool AquaScheme::OpenScheme(const QString& path)
	{
		SchemeGraph loaded;
		if (!LoadGraph(path, loaded))
			return false;

		ClearRuntime();

		graph_ = std::move(loaded);
		path_ = path;
		transient_ = false;

		// Restore the auto-save preference stored with the scheme.
		autosave_ = graph_.autosave;
		if (window_)
			window_->SetAutoSave(autosave_);

		for (const auto& node : graph_.nodes)
			BuildNode(node);

		WireArks();

		aqua::AquaDatabase::Instance().SetCurrentScheme(path_);
		UpdateWindowPath();
		RefreshWindow();
		if (window_)
			window_->ResetViewOrigin();
		return true;
	}

	void AquaScheme::NewScheme()
	{
		ClearRuntime();
		path_.clear();
		transient_ = false;
		graph_.autosave = autosave_;
		aqua::AquaDatabase::Instance().SetCurrentScheme(QString());

		for (const auto& node : graph_.nodes)
			BuildNode(node);

		WireArks();
		UpdateWindowPath();
		RefreshWindow();
	}

	void AquaScheme::NewFileScheme()
	{
		// Make sure the database exists even when Initialize() is skipped (a
		// file was opened straight from the command line): it is needed later
		// if the user decides to save this scheme.
		aqua::AquaDatabase::Instance().Initialize();

		// A scheme built for an opened file is transient: it is deliberately not
		// tied to any file and never autosaved, so it cannot clobber the user's
		// saved working scheme.
		transient_ = true;

		// Remove the existing nodes through the normal path so listeners (tabs,
		// storage) are notified before the objects are destroyed.
		ClearRuntime();

		// A scheme built for an opened file is deliberately not tied to any
		// file: clearing the path keeps autosave a no-op and leaves the scheme
		// the user was working with on disk intact.
		path_.clear();

		BuildDefaultScheme();

		for (const auto& node : graph_.nodes)
			BuildNode(node);

		WireArks();
		UpdateWindowPath();
		RefreshWindow();
		if (window_)
			window_->ResetViewOrigin();
	}

	void AquaScheme::ClearRuntime()
	{
		if (storage_)
		{
			const std::vector<std::string> ids = storage_->GetAllIds();
			for (const auto& id : ids)
				emit NodeRemoved(ToQString(id));
			storage_->Clear();
		}
		graph_.Clear();
	}

	void AquaScheme::BuildDefaultScheme()
	{
		graph_.nodes = {
			{ "file_source_0",      "File Source",      ArkIcon(aqua::kFileSource),      aqua::kFileSource,      QPointF(40.0, 60.0) },
			{ "spectral_viewer_0",  "Spectral Viewer",  ArkIcon(aqua::kSpectralViewer),  aqua::kSpectralViewer,  QPointF(260.0, 40.0) },
			{ "selection_writer_0", "Selection Writer", ArkIcon(aqua::kSelectionWriter), aqua::kSelectionWriter, QPointF(260.0, 140.0) },
			{ "demodulator_0",      "Demodulator",      ArkIcon(aqua::kCcmDemodulator),  aqua::kCcmDemodulator,  QPointF(260.0, 240.0) },
		};

		graph_.links = {
			{ "file_source_0",     "spectral_viewer_0",  LinkKind::kSourceSink },
			{ "file_source_0",     "selection_writer_0", LinkKind::kSourceSink },
			{ "file_source_0",     "demodulator_0",      LinkKind::kSourceSink },
			{ "spectral_viewer_0", "selection_writer_0", LinkKind::kSourceSink },
			{ "spectral_viewer_0", "demodulator_0",      LinkKind::kCommand },
		};
	}

	void AquaScheme::BuildNode(const SchemeNode& node)
	{
		if (!storage_ || node.type == aqua::kUnknown)
			return;

		ShipEntry entry;
		try
		{
			entry = ship_builder_.BuildNewShip(node.type, owner_);
		}
		catch (...)
		{
			// A misbehaving ark constructor must not take down the whole scheme.
			return;
		}

		entry.type = node.type;
		if (entry.ark && !node.settings.isEmpty())
		{
			try
			{
				entry.ark->SetSettings(node.settings);
			}
			catch (...)
			{
			}
		}
		storage_->Add(node.id, entry);

		// Live identity tracking: when the ark changes its presentation at
		// runtime (FileSource -> SDR Immitator), refresh the node in place.
		// Cross-thread emissions are delivered queued, since this object lives
		// in the GUI thread.
		if (entry.ark)
		{
			const std::string node_id = node.id;
			connect(entry.ark.get(), &aqua::ArkInterface::ArkInfoChanged, this,
				[this, node_id]() { RefreshNodeInfo(node_id); });
			// SetSettings above may have switched the ark's identity (e.g. the
			// SDR-imitation flag) before this connection existed, so sync the
			// node to the live ark state once, now that it is built. Use the
			// lightweight path: no save / no re-entrant window refresh during
			// construction (the caller refreshes once after all nodes exist).
			RefreshNodeInfo(node.id, false);
		}

		emit NodeAdded(ToQString(node.id));
	}

	void AquaScheme::RefreshNodeInfo(const std::string& node_id, bool notify_and_save)
	{
		if (!storage_)
			return;

		ShipEntry* entry = storage_->Get(node_id);
		SchemeNode* node = graph_.FindNode(node_id);
		if (!entry || !entry->ark || !node)
			return;

		const aqua::ArkInfo info = entry->ark->GetArkInfo();
		node->title = info.title ? info.title : node->title;
		node->icon_path = info.icon_path ? info.icon_path : node->icon_path;
		node->ports = info.ports; // live port counts -> scene redraws them
		// Keep the persisted type as-is (it identifies what to rebuild on the
		// next load); track the live identity in the storage entry so lookups
		// (e.g. "find the file source") keep working after a mode switch.
		entry->type = info.type.type;

		if (!notify_and_save)
			return; // load-time sync: fields only, caller handles the rest

		RefreshWindow();
		MaybeSave();

		emit NodeInfoChanged(ToQString(node_id));
	}

	void AquaScheme::WireArks()
	{
		for (const auto& link : graph_.links)
			WireLink(link);
	}

	void AquaScheme::WireLink(const SchemeLink& link)
	{
		if (!storage_)
			return;

		const ShipEntry* from = storage_->Get(link.from);
		const ShipEntry* to = storage_->Get(link.to);
		if (!from || !to || !from->ark || !to->ark)
			return;

		if (link.kind == LinkKind::kCommand)
			ShipBuilder::Bind_Cmd(from->ark, to->ark);
		else
			ShipBuilder::Bind_SrcSink(from->ark, to->ark);
	}

	void AquaScheme::UnwireLink(const SchemeLink& link)
	{
		if (!storage_)
			return;

		ShipEntry* from = storage_->Get(link.from);
		ShipEntry* to = storage_->Get(link.to);
		if (!from || !to || !from->ark || !to->ark)
			return;

		if (link.kind == LinkKind::kCommand)
			ShipBuilder::Unbind_Cmd(from->ark, to->ark);
		else
			ShipBuilder::Unbind_SrcSink(from->ark, to->ark);
	}

	QString AquaScheme::AddNode(aqua::ArkType type, const QPointF& position)
	{
		SchemeNode node;
		node.id = UniqueNodeId(type);
		node.title = ArkTitle(type);
		node.icon_path = ArkIcon(type);
		node.type = type;
		node.position = position;
		node.ports = ArkPorts(type);

		graph_.nodes.push_back(node);
		BuildNode(graph_.nodes.back());
		RefreshWindow();
		MaybeSave();

		const QString node_id = ToQString(node.id);
		if (ArkPresentation(type) == ShipPresentation::kDialog)
		{
			// Defer so the settings dialog is not opened from inside a drop event.
			QTimer::singleShot(0, this, [this, node_id]() { ConfigureNode(node_id); });
		}
		return node_id;
	}

	bool AquaScheme::RemoveNode(const QString& node_id)
	{
		const std::string id = ToStdString(node_id);
		if (!graph_.HasNode(id))
			return false;

		// Unbind the incident links while both arks are still alive, then drop
		// the node (which removes the links from the graph as well).
		std::vector<SchemeLink> incident;
		for (const auto& link : graph_.links)
		{
			if (link.from == id || link.to == id)
				incident.push_back(link);
		}
		for (const auto& link : incident)
			UnwireLink(link);

		graph_.RemoveNode(id);

		// Notify listeners first (e.g. the tab is removed), then destroy the ark.
		emit NodeRemoved(node_id);
		RefreshWindow();

		if (storage_)
			storage_->Remove(id);

		MaybeSave();
		return true;
	}

	bool AquaScheme::RemoveLink(const std::string& from, const std::string& to)
	{
		const SchemeLink* link = graph_.FindLink(from, to);
		if (!link)
			return false;

		UnwireLink(*link);
		graph_.RemoveLink(from, to);
		RefreshWindow();
		MaybeSave();
		return true;
	}

	QString AquaScheme::FindFileSourceNodeId() const
	{
		// Insertion order makes the choice deterministic (prompt 8.2). The graph
		// node type is the persisted registry id and does not change when the node
		// flips to the SDR-imitation identity, so this also finds an SDR-mode file
		// source (prompt 8.3).
		for (const auto& node : graph_.nodes)
			if (node.type == aqua::kFileSource)
				return ToQString(node.id);
		return QString();
	}

	void AquaScheme::ConfigureNode(const QString& node_id)
	{
		const std::string id = ToStdString(node_id);
		ShipEntry* entry = storage_ ? storage_->Get(id) : nullptr;
		if (!entry || !entry->ark)
			return;

		if (entry->presentation != ShipPresentation::kDialog)
		{
			// Window-type arks live in a tab: ask the host to bring it forward.
			emit NodeActivationRequested(node_id);
			return;
		}

		QPointer<QWidget> widget = ShipBuilder::GetWindow(entry->ark);
		QDialog* dialog = qobject_cast<QDialog*>(widget.data());
		if (!dialog)
			return;

		dialog->exec();

		if (SchemeNode* node = graph_.FindNode(id))
		{
			try
			{
				node->settings = entry->ark->GetSettings();
			}
			catch (...)
			{
			}
		}
		MaybeSave();
	}

	bool AquaScheme::Save()
	{
		return SaveScheme();
	}

	bool AquaScheme::SaveInteractive()
	{
		if (path_.isEmpty())
		{
			const QString suggested = aqua::SchemeDirectory() + QStringLiteral("/scheme.json");
			// The scheme window owns the Save button, but File -> Save must work even
			// when it was never opened: fall back to a dialog parented to the main
			// window so a brand-new scheme can still be created.
			const QString chosen = window_
				? window_->AskSavePath(suggested)
				: QFileDialog::getSaveFileName(owner_, QStringLiteral("Save scheme"),
				                              suggested, QStringLiteral("Scheme files (*.json)"));
			if (chosen.isEmpty())
				return false;
			path_ = chosen;
		}

		return SaveScheme();
	}

	bool AquaScheme::SaveScheme()
	{
		if (path_.isEmpty())
			return false;

		// Pull the current configuration back from the live arks so runtime
		// changes (chosen file, output folder) are persisted.
		if (storage_)
		{
			for (auto& node : graph_.nodes)
			{
				const ShipEntry* entry = storage_->Get(node.id);
				if (entry && entry->ark)
				{
					try
					{
						node.settings = entry->ark->GetSettings();
					}
					catch (...)
					{
					}
				}
			}
		}

		if (!SaveGraph(path_, graph_))
			return false;

		aqua::AquaDatabase::Instance().SetCurrentScheme(path_);
		UpdateWindowPath();
		return true;
	}

	void AquaScheme::MaybeSave()
	{
		if (!autosave_ || transient_)
			return;

		// A normal working scheme with no explicit path is persisted to a
		// dedicated default file so it survives restarts (reloaded via the
		// database on the next launch).
		if (path_.isEmpty())
			path_ = aqua::SchemeDirectory() + QStringLiteral("/current.json");

		SaveScheme();
	}

	std::string AquaScheme::UniqueNodeId(aqua::ArkType type) const
	{
		const std::string base = ArkKey(type);
		int index = 0;
		std::string candidate = base + "_" + std::to_string(index);
		while (graph_.HasNode(candidate))
			candidate = base + "_" + std::to_string(++index);
		return candidate;
	}

	void AquaScheme::RefreshWindow()
	{
		if (window_)
			window_->Refresh();
	}

	void AquaScheme::UpdateWindowPath()
	{
		if (window_)
			window_->SetSchemePath(path_);
	}

	void AquaScheme::ShowWindow()
	{
		if (!window_)
		{
			window_ = std::make_unique<AquaSchemeWindow>(owner_);
			connect(window_.get(), &AquaSchemeWindow::NodeDropRequested,
				this, &AquaScheme::OnNodeDropRequested);
			connect(window_.get(), &AquaSchemeWindow::NodeDeleteRequested,
				this, &AquaScheme::OnNodeDeleteRequested);
			connect(window_.get(), &AquaSchemeWindow::NodeDoubleClicked,
				this, &AquaScheme::OnNodeDoubleClicked);
			connect(window_.get(), &AquaSchemeWindow::LinkCreateRequested,
				this, &AquaScheme::OnLinkCreateRequested);
			connect(window_.get(), &AquaSchemeWindow::LinkDeleteRequested,
				this, &AquaScheme::OnLinkDeleteRequested);
			connect(window_.get(), &AquaSchemeWindow::GraphChanged,
				this, &AquaScheme::OnGraphChanged);
			connect(window_.get(), &AquaSchemeWindow::SaveRequested,
				this, &AquaScheme::OnSaveRequested);
			connect(window_.get(), &AquaSchemeWindow::NewRequested,
				this, &AquaScheme::OnNewRequested);
			connect(window_.get(), &AquaSchemeWindow::ChooseRequested,
				this, &AquaScheme::OnChooseRequested);
			connect(window_.get(), &AquaSchemeWindow::AutoSaveChanged,
				this, &AquaScheme::OnAutoSaveChanged);
		}

		window_->SetGraph(&graph_);
		window_->SetAutoSave(autosave_);
		window_->SetSchemePath(path_);
		window_->Refresh();
		window_->show();
		window_->raise();
		window_->activateWindow();
		window_->ResetViewOrigin();
	}

	void AquaScheme::OnNodeDropRequested(int ark_type, const QPointF& position)
	{
		AddNode(static_cast<aqua::ArkType>(ark_type), position);
	}

	void AquaScheme::OnNodeDeleteRequested(const QString& node_id)
	{
		RemoveNode(node_id);
	}

	void AquaScheme::OnNodeDoubleClicked(const QString& node_id)
	{
		ConfigureNode(node_id);
	}

	void AquaScheme::OnLinkCreateRequested(const QString& from, const QString& to, int kind, int from_port, int to_port)
	{
		const std::string from_id = ToStdString(from);
		const std::string to_id = ToStdString(to);
		if (from_id == to_id || !graph_.HasNode(from_id) || !graph_.HasNode(to_id))
			return;

		if (graph_.FindLink(from_id, to_id))
			return;

		SchemeLink link;
		link.from = from_id;
		link.to = to_id;
		link.kind = (static_cast<LinkKind>(kind) == LinkKind::kCommand)
				? LinkKind::kCommand
				: LinkKind::kSourceSink;
		link.from_port = from_port;
		link.to_port = to_port;

		graph_.links.push_back(link);
		WireLink(link);
		RefreshWindow();
		MaybeSave();
	}

	void AquaScheme::OnLinkDeleteRequested(const QString& from, const QString& to)
	{
		RemoveLink(ToStdString(from), ToStdString(to));
	}

	void AquaScheme::OnGraphChanged()
	{
		MaybeSave();
	}

	void AquaScheme::OnSaveRequested()
	{
		SaveInteractive();
	}

	void AquaScheme::OnNewRequested()
	{
		NewScheme();
	}

	void AquaScheme::OnChooseRequested()
	{
		const QString start_dir = path_.isEmpty()
			? aqua::SchemeDirectory()
			: QFileInfo(path_).absolutePath();
		const QString chosen = window_ ? window_->AskOpenPath(start_dir) : QString();
		if (chosen.isEmpty())
			return;

		if (!OpenScheme(chosen))
			QMessageBox::warning(window_.get(), tr("Scheme"), tr("Failed to load the selected scheme."));
	}

	void AquaScheme::OnAutoSaveChanged(bool enabled)
	{
		autosave_ = enabled;
		graph_.autosave = enabled;
		if (enabled)
			MaybeSave();
		else if (!path_.isEmpty())
			// Turning the preference off is itself a deliberate change worth
			// recording, so persist it once even though autosave is now disabled.
			SaveScheme();
	}
}
