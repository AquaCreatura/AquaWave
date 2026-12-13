#pragma once

#include "SchemeDefs.h"
#include "ShipBuilder.h"
#include "ShipStorage.h"

#include <QtCore/qobject.h>
#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>

#include <memory>
#include <string>

class QWidget;

namespace scheme
{
	class AquaSchemeWindow;

	class AquaScheme : public QObject
	{
		Q_OBJECT
	public:
		explicit AquaScheme(ShipStorage* storage, QWidget* owner = nullptr, QObject* parent = nullptr);
		~AquaScheme() override;

		// Loads the scheme remembered in AquaWave.db (or a default one) and
		// prepares the in-memory graph. Call once at startup.
		void Initialize();
		void ShowWindow();

		const SchemeGraph& GetGraph() const { return graph_; }
		QString GetPath() const { return path_; }

		void NewScheme();
		bool OpenScheme(const QString& path);
		bool SaveInteractive();
		bool Save();

		QString AddNode(aqua::ArkType type, const QPointF& position);
		bool RemoveNode(const QString& node_id);
		void ConfigureNode(const QString& node_id);

		// Deterministically locate a file-capable source in the CURRENT scheme so
		// "File -> Open" can reuse it instead of rebuilding the graph (prompt 8).
		// Matches the persisted node type, which stays "file_source" even after
		// the node switches into the SDR-imitation identity, so an SDR-mode File
		// Source is found too (prompt 8.3). Returns the first match in insertion
		// order; an empty string when the scheme has no file source.
		QString FindFileSourceNodeId() const;

		// Builds a fresh default scheme for a newly opened file. The scheme
		// lives in memory only: it has no path on disk and is never autosaved,
		// so a scheme the user already saved is left untouched. The user can
		// still save this one explicitly from the scheme window.
		void NewFileScheme();

	signals:
		void NodeAdded(const QString& node_id);
		void NodeRemoved(const QString& node_id);
		void NodeActivationRequested(const QString& node_id);
		// Node identity changed at runtime (ark emitted ArkInfoChanged):
		// the title/icon/ports on the scheme, and the hosting tab, must be
		// refreshed. The graph keeps the original persisted type; the live
		// identity is always available from the ark itself.
		void NodeInfoChanged(const QString& node_id);

	private slots:
		void OnNodeDropRequested(int ark_type, const QPointF& position);
		void OnNodeDeleteRequested(const QString& node_id);
		void OnNodeDoubleClicked(const QString& node_id);
		void OnLinkCreateRequested(const QString& from, const QString& to, int kind, int from_port, int to_port);
		void OnLinkDeleteRequested(const QString& from, const QString& to);
		void OnGraphChanged();
		void OnSaveRequested();
		void OnNewRequested();
		void OnChooseRequested();
		void OnAutoSaveChanged(bool enabled);

	private:
		void ClearRuntime();
		void BuildDefaultScheme();
		void BuildNode(const SchemeNode& node);
		// Pulls the live ArkInfo from the ark and refreshes the persisted node
		// fields (title/icon) plus the scheme presentation (ports).
		void RefreshNodeInfo(const std::string& node_id, bool notify_and_save = true);
		void WireArks();
		void WireLink(const SchemeLink& link);
		void UnwireLink(const SchemeLink& link);
		bool RemoveLink(const std::string& from, const std::string& to);
		bool SaveScheme();
		void MaybeSave();
		void RefreshWindow();
		void UpdateWindowPath();
		std::string UniqueNodeId(aqua::ArkType type) const;

		SchemeGraph							graph_;
		ShipBuilder							ship_builder_;
		ShipStorage*						storage_ = nullptr;
		QWidget*							owner_ = nullptr;
		std::unique_ptr<AquaSchemeWindow>	window_;
		QString								path_;
		bool								autosave_ = true;
		// A scheme built for an opened file is transient: it is never written to
		// disk nor recorded as the current scheme, so it cannot clobber the
		// user's saved working scheme. A normal scheme persists (auto-saved to a
		// default file) and is reloaded from the database on the next start.
		bool								transient_ = false;
	};
}
