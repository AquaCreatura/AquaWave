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

		void SetScheme(const QString& path);
		void ResetToDefault();
		void ShowWindow();

		const SchemeGraph& GetGraph() const { return graph_; }

		QString AddNode(aqua::ArkType type, const QPointF& position);
		bool RemoveNode(const QString& node_id);
		void ConfigureNode(const QString& node_id);
		void Save();

	signals:
		void NodeAdded(const QString& node_id);
		void NodeRemoved(const QString& node_id);
		void NodeActivationRequested(const QString& node_id);

	private slots:
		void OnNodeDropRequested(int ark_type, const QPointF& position);
		void OnNodeDeleteRequested(const QString& node_id);
		void OnNodeDoubleClicked(const QString& node_id);
		void OnLinkCreateRequested(const QString& from, const QString& to, int kind);
		void OnGraphChanged();

	private:
		void BuildDefaultScheme();
		void BuildNode(const SchemeNode& node);
		void WireArks();
		void WireLink(const SchemeLink& link);
		void SaveScheme();
		void RefreshWindow();
		std::string UniqueNodeId(aqua::ArkType type) const;

		SchemeGraph							graph_;
		ShipBuilder							ship_builder_;
		ShipStorage*						storage_ = nullptr;
		QWidget*							owner_ = nullptr;
		std::unique_ptr<AquaSchemeWindow>	window_;
		QString								path_;
	};
}
