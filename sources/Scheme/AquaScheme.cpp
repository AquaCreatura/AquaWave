#include "AquaScheme.h"

#include "AquaSchemeWindow.h"
#include "SchemeCatalog.h"
#include "SchemeSerializer.h"

#include "Arks/Interfaces/ark_interface.h"

#include <QtCore/qmetaobject.h>
#include <QtCore/qtimer.h>
#include <QtWidgets/qdialog.h>

namespace scheme
{
	AquaScheme::AquaScheme(ShipStorage* storage, QWidget* owner, QObject* parent)
		: QObject(parent)
		, storage_(storage)
		, owner_(owner)
	{
	}

	AquaScheme::~AquaScheme() = default;

	void AquaScheme::SetScheme(const QString& path)
	{
		graph_.Clear();
		if (storage_)
			storage_->Clear();
		path_ = path;

		if (path_.isEmpty() || !LoadGraph(path_, graph_))
		{
			BuildDefaultScheme();
			SaveScheme();
		}

		for (const auto& node : graph_.nodes)
			BuildNode(node);

		WireArks();
		RefreshWindow();
	}

	void AquaScheme::ResetToDefault()
	{
		// Remove the existing nodes through the normal path so listeners (tabs,
		// storage) are notified before the objects are destroyed.
		while (!graph_.nodes.empty())
			RemoveNode(ToQString(graph_.nodes.back().id));

		BuildDefaultScheme();

		for (const auto& node : graph_.nodes)
			BuildNode(node);

		WireArks();
		RefreshWindow();
		SaveScheme();
	}

	void AquaScheme::BuildDefaultScheme()
	{
		graph_.nodes = {
			{ "file_source_0",      "File Source",      ArkIcon(aqua::kFileSource),      aqua::kFileSource,      QPointF(40.0, 210.0) },
			{ "spectral_viewer_0",  "Spectral Viewer",  ArkIcon(aqua::kSpectralViewer),  aqua::kSpectralViewer,  QPointF(280.0, 80.0) },
			{ "selection_writer_0", "Selection Writer", ArkIcon(aqua::kSelectionWriter), aqua::kSelectionWriter, QPointF(520.0, 210.0) },
			{ "demodulator_0",      "Demodulator",      ArkIcon(aqua::kCcmDemodulator),  aqua::kCcmDemodulator,  QPointF(280.0, 340.0) },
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

		ShipEntry entry = ship_builder_.BuildNewShip(node.type, owner_);
		entry.type = node.type;
		if (entry.ark && !node.settings.isEmpty())
			entry.ark->SetSettings(node.settings);
		storage_->Add(node.id, entry);

		emit NodeAdded(ToQString(node.id));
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

	QString AquaScheme::AddNode(aqua::ArkType type, const QPointF& position)
	{
		SchemeNode node;
		node.id = UniqueNodeId(type);
		node.title = ArkTitle(type);
		node.icon_path = ArkIcon(type);
		node.type = type;
		node.position = position;

		graph_.nodes.push_back(node);
		BuildNode(graph_.nodes.back());
		RefreshWindow();
		SaveScheme();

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

		graph_.RemoveNode(id);

		// Notify listeners first (e.g. the tab is removed), then destroy the ark.
		emit NodeRemoved(node_id);
		RefreshWindow();

		if (storage_)
			storage_->Remove(id);

		SaveScheme();
		return true;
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
			node->settings = entry->ark->GetSettings();
		SaveScheme();
	}

	void AquaScheme::Save()
	{
		SaveScheme();
	}

	void AquaScheme::SaveScheme()
	{		if (path_.isEmpty())
			return;

		// Pull the current configuration back from the live arks so runtime
		// changes (chosen file, output folder) are persisted.
		if (storage_)
		{
			for (auto& node : graph_.nodes)
			{
				const ShipEntry* entry = storage_->Get(node.id);
				if (entry && entry->ark)
					node.settings = entry->ark->GetSettings();
			}
		}

		SaveGraph(path_, graph_);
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
			connect(window_.get(), &AquaSchemeWindow::GraphChanged,
				this, &AquaScheme::OnGraphChanged);
		}

		window_->SetGraph(&graph_);
		window_->Refresh();
		window_->show();
		window_->raise();
		window_->activateWindow();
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

	void AquaScheme::OnLinkCreateRequested(const QString& from, const QString& to, int kind)
	{
		const std::string from_id = ToStdString(from);
		const std::string to_id = ToStdString(to);
		if (from_id == to_id || !graph_.HasNode(from_id) || !graph_.HasNode(to_id))
			return;

		for (const auto& link : graph_.links)
		{
			if (link.from == from_id && link.to == to_id)
				return;
		}

		SchemeLink link;
		link.from = from_id;
		link.to = to_id;
		link.kind = (static_cast<LinkKind>(kind) == LinkKind::kCommand)
				? LinkKind::kCommand
				: LinkKind::kSourceSink;

		graph_.links.push_back(link);
		WireLink(link);
		RefreshWindow();
		SaveScheme();
	}

	void AquaScheme::OnGraphChanged()
	{
		SaveScheme();
	}
}
