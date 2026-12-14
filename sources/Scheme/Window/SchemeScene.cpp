#include "SchemeScene.h"

#include "SchemeStyle.h"
#include "Utilities/ThemeManager.h"

#include <QtCore/qpair.h>
#include <QtCore/qstringlist.h>
#include <QtCore/qvector.h>
#include <QtGui/qpainter.h>

#include <algorithm>
#include <QPointer>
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
		setSceneRect(0.0, 0.0, style::kSceneBaseWidth, style::kSceneBaseHeight);
		style::ApplyTheme(aqua::ThemeManager::instance().isDark());
		setBackgroundBrush(style::kBackground);

		// Follow the active theme live: recolour the palette, refresh the canvas
		// background and repaint every node/link. QPointer guards against the
		// scene being destroyed while the listener is still registered.
		QPointer<SchemeScene> self(this);
		aqua::ThemeManager::instance().addListener(this, [self](aqua::Theme t) {
			if (!self)
				return;
			const bool dark = (t == aqua::Theme::Dark);
			style::ApplyTheme(dark);
			self->setBackgroundBrush(style::kBackground);
			// Node icons are theme-specific (light/dark glyph variants).
			for (SchemeNodeItem* node : self->node_items_)
				node->ReloadIcon();
			self->update();
		});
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
		node_items_.clear();
		link_items_.clear();
		linking_ = false;
		link_from_ = nullptr;
		link_from_port_ = SchemeNodeItem::Port::kNone;
		rubber_band_rect_ = QRectF();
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

			node_items.emplace(node.id, item);
			node_items_.push_back(item);
		}

		for (const auto& link : graph_->links)
		{
			auto from = node_items.find(link.from);
			auto to = node_items.find(link.to);
			if (from == node_items.end() || to == node_items.end())
				continue;

			auto* item = new SchemeLinkItem(from->second, to->second, link.kind,
				link.from_port, link.to_port);
			addItem(item);
			link_items_.push_back(item);
		}

		ShrinkSceneToNodes();
		update();
	}

	void SchemeScene::UpdateLinkSync()
	{
		for (SchemeLinkItem* link : link_items_)
			link->Sync();
	}

	void SchemeScene::ShrinkSceneToNodes(bool expand_only)
	{
		// Пока идёт активный drag любого item, менять sceneRect в меньшую
		// сторону нельзя: view клампит scroll и нод «уезжает» от курсора
		// (это же и причина падения — setSceneRect из mouseMove/Release).
		if (mouseGrabberItem() != nullptr)
			expand_only = true;

		const QRectF current = sceneRect();

		double max_x = 0.0;
		double max_y = 0.0;

		for (SchemeNodeItem* node : node_items_)
		{
			const QRectF rect = node->boundingRect().translated(node->pos());
			max_x = std::max(max_x, rect.right());
			max_y = std::max(max_y, rect.bottom());
		}

		for (SchemeLinkItem* link : link_items_)
		{
			const QRectF rect = link->boundingRect().translated(link->pos());
			max_x = std::max(max_x, rect.right());
			max_y = std::max(max_y, rect.bottom());
		}

		const double margin = style::kSceneMargin;

		double width = std::max(style::kSceneBaseWidth, max_x + margin);
		double height = std::max(style::kSceneBaseHeight, max_y + margin);

		if (expand_only)
		{
			width = std::max(width, current.width());
			height = std::max(height, current.height());
		}

		if (width != current.width() || height != current.height())
			setSceneRect(0.0, 0.0, width, height);
	}

	void SchemeScene::OnNodePositionChanged(SchemeNodeItem* item)
	{
		if (!graph_ || !item)
			return;

		if (SchemeNode* node = graph_->FindNode(item->NodeId()))
			node->position = item->pos();

		UpdateLinkSync();
		ShrinkSceneToNodes(true);
	}

	void SchemeScene::OnNodeMoveFinished()
	{
		if (QGraphicsItem* grabber = mouseGrabberItem())
			grabber->ungrabMouse();

		ShrinkSceneToNodes(/*expand_only=*/false);
		emit GraphChanged();
	}

	void SchemeScene::BeginLink(SchemeNodeItem* node, SchemeNodeItem::Port port, int port_index,
		const QPointF& scene_pos)
	{
		if (!node || port == SchemeNodeItem::Port::kNone)
			return;

		linking_ = true;
		link_from_ = node;
		link_from_port_ = port;
		link_from_index_ = port_index;
		link_cursor_ = scene_pos;
		update();
	}

	void SchemeScene::FinishLink(const QPointF& scene_pos)
	{
		SchemeNodeItem* target = NodeItemAt(scene_pos);
		if (target && target != link_from_)
		{
			int target_index = 0;
			const SchemeNodeItem::Port target_port = target->PortAt(target->mapFromScene(scene_pos), &target_index);
			if (IsPortCompatible(link_from_port_, target_port))
			{
				SchemeNodeItem* source = link_from_;
				SchemeNodeItem* sink = target;
				int from_port = link_from_index_;
				int to_port = target_index;
				if (link_from_port_ == SchemeNodeItem::Port::kInput)
				{
					std::swap(source, sink);
					std::swap(from_port, to_port);
				}

				const int kind = (link_from_port_ == SchemeNodeItem::Port::kCommand)
					? static_cast<int>(LinkKind::kCommand)
					: static_cast<int>(LinkKind::kSourceSink);

				QString source_id = source->NodeIdQ();
				QString sink_id = sink->NodeIdQ();

				if (QGraphicsItem* grabber = mouseGrabberItem())
					grabber->ungrabMouse();

				emit LinkCreateRequested(source_id, sink_id, kind, from_port, to_port);
			}
		}

		linking_ = false;
		link_from_ = nullptr;
		link_from_port_ = SchemeNodeItem::Port::kNone;
		link_from_index_ = 0;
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

	void SchemeScene::SetRubberBand(const QRectF& rect)
	{
		const QRectF normalized = rect.normalized();
		if (normalized == rubber_band_rect_)
			return;

		update(rubber_band_rect_.united(normalized));
		rubber_band_rect_ = normalized;
	}

	void SchemeScene::ClearRubberBand()
	{
		if (rubber_band_rect_.isNull())
			return;

		update(rubber_band_rect_);
		rubber_band_rect_ = QRectF();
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

	void SchemeScene::mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event)
	{
		// Handle the double click on the scene level instead of the item level:
		// a movable item can swallow the event (the first click starts a move),
		// so relying on QGraphicsItem::mouseDoubleClickEvent is not reliable.
		if (event->button() == Qt::LeftButton)
		{
			if (SchemeNodeItem* node = NodeItemAt(event->scenePos()))
			{
				emit NodeDoubleClicked(node->NodeIdQ());
				event->accept();
				return;
			}
		}

		QGraphicsScene::mouseDoubleClickEvent(event);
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

			// Guess the target port so the preview bends like the final link.
			SchemeNodeItem::Port target_port = SchemeNodeItem::Port::kInput;
			if (command)
				target_port = SchemeNodeItem::Port::kCommand;
			else if (link_from_port_ == SchemeNodeItem::Port::kInput)
				target_port = SchemeNodeItem::Port::kOutput;

			const QPointF from = link_from_->mapToScene(
				link_from_->PortPos(anchor_port, link_from_index_));
			painter->setBrush(Qt::NoBrush);
			painter->drawPath(SchemeLinkItem::BuildPath(from, anchor_port, link_cursor_, target_port));
		}

		if (!rubber_band_rect_.isNull())
		{
			painter->setPen(QPen(QColor(60, 120, 200), 0, Qt::DashLine));
			painter->setBrush(QColor(60, 120, 200, 40));
			painter->drawRect(rubber_band_rect_);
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