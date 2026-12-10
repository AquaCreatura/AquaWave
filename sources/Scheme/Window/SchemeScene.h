#pragma once

#include "Scheme/SchemeDefs.h"
#include "SchemeNodeItem.h"

#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>
#include <QtWidgets/qgraphicsscene.h>

#include <vector>

namespace scheme
{
	// Owns the graphical items for the current graph and translates user input
	// (link dragging, selection, drops) into signals for the logic layer.
	class SchemeScene : public QGraphicsScene
	{
		Q_OBJECT
	public:
		explicit SchemeScene(QObject* parent = nullptr);

		void SetGraph(SchemeGraph* graph);
		void Rebuild();
		QPointF SuggestPosition() const;

		void BeginLink(SchemeNodeItem* node, SchemeNodeItem::Port port, int port_index,
			const QPointF& scene_pos);
		void RequestNodeDrop(int ark_type, const QPointF& scene_pos);
		void DeleteSelection();

	signals:
		void NodeDropRequested(int ark_type, const QPointF& position);
		void NodeDeleteRequested(const QString& node_id);
		void NodeDoubleClicked(const QString& node_id);
		void LinkCreateRequested(const QString& from, const QString& to, int kind, int from_port, int to_port);
		void LinkDeleteRequested(const QString& from, const QString& to);
		void GraphChanged();
	public:
		void SetRubberBand(const QRectF& rect);
		void ClearRubberBand();

	private:
		QRectF rubber_band_rect_;
	protected:
		void mouseMoveEvent(QGraphicsSceneMouseEvent* event) override;
		void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;
		void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) override;
		void drawForeground(QPainter* painter, const QRectF& rect) override;

	private slots:
		void OnNodePositionChanged(SchemeNodeItem* item);
		void OnNodeMoveFinished();

	private:
		void ClearItems();
		void UpdateLinkSync();
		void ShrinkSceneToNodes(bool expand_only = false);
		void FinishLink(const QPointF& scene_pos);
		SchemeNodeItem* NodeItemAt(const QPointF& scene_pos) const;

		SchemeGraph*					graph_ = nullptr;
		std::vector<SchemeNodeItem*>	node_items_;
		std::vector<SchemeLinkItem*>	link_items_;

		bool							linking_ = false;
		SchemeNodeItem*					link_from_ = nullptr;
		SchemeNodeItem::Port			link_from_port_ = SchemeNodeItem::Port::kNone;
		int								link_from_index_ = 0;
		QPointF							link_cursor_;
	};
}
