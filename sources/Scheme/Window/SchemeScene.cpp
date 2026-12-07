#include "SchemeScene.h"

#include "SchemeStyle.h"

#include <QtCore/qpair.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvector.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qpen.h>
#include <QtWidgets/qgraphicsitem.h>
#include <QtWidgets/qgraphicssceneevent.h>

#include <unordered_map>
#include <utility>

namespace scheme
{
	namespace
	{
		bool IsPortCompatible(SchemeNodeItem::Port from, SchemeNodeItem::Port to)
		{
			if (from == SchemeNodeItem::Port::kOutput && to == SchemeNodeItem::Port::kInput)
				return true;
			if (from == SchemeNodeItem::Port::kInput && to == SchemeNodeItem::Port::kOutput)
				return true;
			return from == SchemeNodeItem::Port::kCommand && to == SchemeNodeItem::Port::kCommand;
		}
	}

	SchemeScene::SchemeScene(QObject* parent)
		: QGraphicsScene(parent)
	{
		setSceneRect(0.0, 0.0, 4000.0, 3000.0);
		setBackgroundBrush(style::kBackground);
	}

	void SchemeScene::SetGraph(SchemeGraph* graph)
	{
		graph_ = graph;
		Rebuild();
	}

	QPointF SchemeScene::SuggestPosition() const
	{
		const int step = graph_ ? static_cast<int>(graph_->nodes.size()) % 8 : 0;
		return QPointF(60.0 + step * 28.0, 60.0 + step * 28.0);
	}

	void SchemeScene::ClearItems()
	{
		link_items_.clear();
		linking_ = false;
		link_from_ = nullptr;
		link_from_port_ = SchemeNodeItem::Port::kNone;
		clear();
	}

	void SchemeScene::Rebuild()
	{
		ClearItems();

		if (!graph_)
		{
			update();
			return;
		}

		std::unordered_map<std::string, SchemeNodeItem*> node_items;
		node_items.reserve(graph_->nodes.size());

		for (const auto& node : graph_->nodes)
		{
			auto* item = new SchemeNodeItem(node);
			item->setPos(node.position);
			addItem(item);

			connect(item, &SchemeNodeItem::PositionChanged, this, &SchemeScene::OnNodePositionChanged);
			connect(item, &SchemeNodeItem::MoveFinished, this, &SchemeScene::OnNodeMoveFinished);
			connect(item, &SchemeNodeItem::DoubleClicked, this, &SchemeScene::NodeDoubleClicked);

			node_items.emplace(node.id, item);
		}

		for (const auto& link : graph_->links)
		{
			auto from = node_items.find(link.from);
			auto to = node_items.find(link.to);
			if (from == node_items.end() || to == node_items.end())
				continue;

			auto* item = new SchemeLinkItem(from->second, to->second, link.kind);
			addItem(item);
			link_items_.push_back(item);
		}

		update();
	}

	void SchemeScene::UpdateLinkSync()
	{
		for (SchemeLinkItem* link : link_items_)
			link->Sync();
	}

	void SchemeScene::OnNodePositionChanged(SchemeNodeItem* item)
	{
		if (!graph_ || !item)
			return;

		if (SchemeNode* node = graph_->FindNode(item->NodeId()))
			node->position = item->pos();

		UpdateLinkSync();
	}

	void SchemeScene::OnNodeMoveFinished()
	{
		emit GraphChanged();
	}

	void SchemeScene::BeginLink(SchemeNodeItem* node, SchemeNodeItem::Port port, const QPointF& scene_pos)
	{
		if (!node || port == SchemeNodeItem::Port::kNone)
			return;

		linking_ = true;
		link_from_ = node;
		link_from_port_ = port;
		link_cursor_ = scene_pos;
		update();
	}

	void SchemeScene::FinishLink(const QPointF& scene_pos)
	{
		SchemeNodeItem* target = NodeItemAt(scene_pos);
		if (target && target != link_from_)
		{
			const SchemeNodeItem::Port target_port = target->PortAt(target->mapFromScene(scene_pos));
			if (IsPortCompatible(link_from_port_, target_port))
			{
				SchemeNodeItem* source = link_from_;
				SchemeNodeItem* sink = target;
				if (link_from_port_ == SchemeNodeItem::Port::kInput)
					std::swap(source, sink);

				const int kind = (link_from_port_ == SchemeNodeItem::Port::kCommand)
					? static_cast<int>(LinkKind::kCommand)
					: static_cast<int>(LinkKind::kSourceSink);

				const QString source_id = source->NodeIdQ();
				const QString sink_id = sink->NodeIdQ();

				// The graph rebuild that follows deletes every item, so drop the
				// mouse grabber first to keep Qt from touching a dead item.
				if (QGraphicsItem* grabber = mouseGrabberItem())
					grabber->ungrabMouse();

				emit LinkCreateRequested(source_id, sink_id, kind);
			}
		}

		linking_ = false;
		link_from_ = nullptr;
		link_from_port_ = SchemeNodeItem::Port::kNone;
		update();
	}

	SchemeNodeItem* SchemeScene::NodeItemAt(const QPointF& scene_pos) const
	{
		const QList<QGraphicsItem*> hits = items(scene_pos);
		for (QGraphicsItem* item : hits)
		{
			if (auto* node = qgraphicsitem_cast<SchemeNodeItem*>(item))
				return node;
		}
		return nullptr;
	}

	void SchemeScene::mouseMoveEvent(QGraphicsSceneMouseEvent* event)
	{
		if (linking_)
		{
			link_cursor_ = event->scenePos();
			event->accept();
			update();
			return;
		}

		QGraphicsScene::mouseMoveEvent(event);
	}

	void SchemeScene::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
	{
		if (linking_)
		{
			event->accept();
			FinishLink(event->scenePos());
			return;
		}

		QGraphicsScene::mouseReleaseEvent(event);
	}

	void SchemeScene::drawForeground(QPainter* painter, const QRectF& rect)
	{
		if (linking_ && link_from_)
		{
			const bool command = (link_from_port_ == SchemeNodeItem::Port::kCommand);
			QPen pen(command ? style::kLinkCommand : style::kLinkData, 2.0, Qt::DashLine);
			painter->setPen(pen);

			SchemeNodeItem::Port anchor_port = SchemeNodeItem::Port::kOutput;
			if (command)
				anchor_port = SchemeNodeItem::Port::kCommand;
			else if (link_from_port_ == SchemeNodeItem::Port::kInput)
				anchor_port = SchemeNodeItem::Port::kInput;

			painter->drawLine(link_from_->mapToScene(link_from_->PortPos(anchor_port)), link_cursor_);
		}

		QGraphicsScene::drawForeground(painter, rect);
	}

	void SchemeScene::RequestNodeDrop(int ark_type, const QPointF& scene_pos)
	{
		emit NodeDropRequested(ark_type, scene_pos);
	}

	void SchemeScene::DeleteSelection()
	{
		const QList<QGraphicsItem*> selected = selectedItems();

		QStringList node_ids;
		QVector<QPair<QString, QString>> link_ids;
		for (QGraphicsItem* item : selected)
		{
			if (auto* node = qgraphicsitem_cast<SchemeNodeItem*>(item))
				node_ids.append(node->NodeIdQ());
			else if (auto* link = qgraphicsitem_cast<SchemeLinkItem*>(item))
				link_ids.append(qMakePair(link->FromId(), link->ToId()));
		}

		for (const auto& pair : link_ids)
			emit LinkDeleteRequested(pair.first, pair.second);

		for (const QString& id : node_ids)
			emit NodeDeleteRequested(id);
	}
}
