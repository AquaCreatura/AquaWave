#pragma once

#include "SchemeDefs.h"

#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qwidget.h>

class QPainter;
class QPaintEvent;
class QMouseEvent;
class QContextMenuEvent;
class QDropEvent;
class QDragEnterEvent;
class QDragMoveEvent;

namespace scheme
{
	class AquaSchemeDrawer : public QWidget
	{
		Q_OBJECT
	public:
		explicit AquaSchemeDrawer(QWidget* parent = nullptr);
		~AquaSchemeDrawer() override;

		void SetGraph(SchemeGraph* graph);
		void Refresh();
		QPointF SuggestPosition() const;

	signals:
		void NodeDropRequested(int ark_type, const QPointF& position);
		void NodeDeleteRequested(const QString& node_id);
		void NodeDoubleClicked(const QString& node_id);
		void LinkCreateRequested(const QString& from, const QString& to, int kind);
		void GraphChanged();

	protected:
		void paintEvent(QPaintEvent* event) override;
		void mousePressEvent(QMouseEvent* event) override;
		void mouseMoveEvent(QMouseEvent* event) override;
		void mouseReleaseEvent(QMouseEvent* event) override;
		void mouseDoubleClickEvent(QMouseEvent* event) override;
		void contextMenuEvent(QContextMenuEvent* event) override;
		void dragEnterEvent(QDragEnterEvent* event) override;
		void dragMoveEvent(QDragMoveEvent* event) override;
		void dropEvent(QDropEvent* event) override;

	private:
		enum class PortKind { kInput, kOutput, kCommand };

		static QRectF NodeRect(const SchemeNode& node);
		static QRectF CloseRect(const SchemeNode& node);
		static QPointF PortPos(const SchemeNode& node, PortKind kind);
		static QPointF LinkAnchor(const SchemeNode& node, LinkKind kind, bool from);
		static bool IsPortCompatible(PortKind from, PortKind to);

		SchemeNode* NodeAt(const QPoint& pos) const;
		bool PortAt(const QPoint& pos, SchemeNode*& node, PortKind& kind) const;

		void DrawLinks(QPainter& painter) const;
		void DrawNode(QPainter& painter, const SchemeNode& node) const;

		SchemeGraph*	graph_ = nullptr;
		QString			dragging_id_;
		QPointF			drag_offset_;

		bool			linking_ = false;
		SchemeNode*		link_from_ = nullptr;
		PortKind		link_from_kind_ = PortKind::kOutput;
		QPointF			link_cursor_;
	};
}
