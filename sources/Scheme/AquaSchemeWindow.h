#pragma once

#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qdialog.h>

#include "ui_AquaSchemeWindow.h"

namespace scheme
{
	struct SchemeGraph;
	class AquaSchemeDrawer;

	class AquaSchemeWindow : public QDialog
	{
		Q_OBJECT
	public:
		explicit AquaSchemeWindow(QWidget* parent = nullptr);
		~AquaSchemeWindow() override;

		void SetGraph(SchemeGraph* graph);
		void Refresh();

	signals:
		void NodeDropRequested(int ark_type, const QPointF& position);
		void NodeDeleteRequested(const QString& node_id);
		void NodeDoubleClicked(const QString& node_id);
		void LinkCreateRequested(const QString& from, const QString& to, int kind);
		void GraphChanged();

	private:
		Ui::AquaSchemeWindow	ui_;
		AquaSchemeDrawer*		drawer_ = nullptr;
	};
}
