#include "AquaSchemeDrawer.h"

#include <QtCore/qline.h>
#include <QtCore/qmimedata.h>
#include <QtGui/qcolor.h>
#include <QtGui/qevent.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qpalette.h>
#include <QtGui/qpen.h>
#include <QtGui/qpixmap.h>
#include <QtWidgets/qmenu.h>

#include <utility>

namespace scheme
{
	namespace
	{
		constexpr qreal kNodeWidth = 180.0;
		constexpr qreal kNodeHeight = 80.0;
		constexpr qreal kNodeRadius = 10.0;
		constexpr qreal kIconSize = 30.0;
		constexpr qreal kCloseSize = 18.0;
		constexpr qreal kCloseInset = 6.0;
		constexpr qreal kPadding = 10.0;
		constexpr qreal kPortRadius = 6.0;

		const QColor kBackgroundColor(0xF5, 0xFA, 0xFF);
		const QColor kNodeColor(0xFF, 0xFF, 0xFF);
		const QColor kNodeBorderColor(0x24, 0x70, 0xB0);
		const QColor kTextColor(0x00, 0x00, 0x00);
		const QColor kInputPortColor(0x4A, 0x96, 0xD8);
		const QColor kOutputPortColor(0x4A, 0x96, 0xD8);
		const QColor kCommandPortColor(0xFF, 0x9F, 0x43);
		const QColor kDataLinkColor(0x4A, 0x96, 0xD8);
		const QColor kCommandLinkColor(0xFF, 0x9F, 0x43);
		const QColor kCloseColor(0xE8, 0x89, 0x2E);
	}

	AquaSchemeDrawer::AquaSchemeDrawer(QWidget* parent)
		: QWidget(parent)
	{
		setAcceptDrops(true);
		setMinimumSize(480, 320);
		setAutoFillBackground(true);

		QPalette pal = palette();
		pal.setColor(QPalette::Window, kBackgroundColor);
		setPalette(pal);
	}

	AquaSchemeDrawer::~AquaSchemeDrawer() = default;

	void AquaSchemeDrawer::SetGraph(SchemeGraph* graph)
	{
		graph_ = graph;
		update();
	}

	void AquaSchemeDrawer::Refresh()
	{
		update();
	}

	QPointF AquaSchemeDrawer::SuggestPosition() const
	{
		const int step = graph_ ? static_cast<int>(graph_->nodes.size()) % 8 : 0;
		return QPointF(60.0 + step * 28.0, 60.0 + step * 28.0);
	}

	QRectF AquaSchemeDrawer::NodeRect(const SchemeNode& node)
	{
		return QRectF(node.position, QSizeF(kNodeWidth, kNodeHeight));
	}

	QRectF AquaSchemeDrawer::CloseRect(const SchemeNode& node)
	{
		const QRectF node_rect = NodeRect(node);
		return QRectF(node_rect.right() - kCloseSize - kCloseInset,
			node_rect.top() + kCloseInset, kCloseSize, kCloseSize);
	}

	QPointF AquaSchemeDrawer::PortPos(const SchemeNode& node, PortKind kind)
	{
		const QRectF rect = NodeRect(node);
		switch (kind)
		{
		case PortKind::kInput:	return QPointF(rect.left(), rect.center().y());
		case PortKind::kOutput:	return QPointF(rect.right(), rect.center().y());
		case PortKind::kCommand:return QPointF(rect.center().x(), rect.bottom());
		}
		return rect.center();
	}

	QPointF AquaSchemeDrawer::LinkAnchor(const SchemeNode& node, LinkKind kind, bool from)
	{
		if (kind == LinkKind::kCommand)
			return PortPos(node, PortKind::kCommand);
		return PortPos(node, from ? PortKind::kOutput : PortKind::kInput);
	}

	bool AquaSchemeDrawer::IsPortCompatible(PortKind from, PortKind to)
	{
		if (from == PortKind::kOutput && to == PortKind::kInput)
			return true;
		if (from == PortKind::kInput && to == PortKind::kOutput)
			return true;
		return from == PortKind::kCommand && to == PortKind::kCommand;
	}

	void AquaSchemeDrawer::paintEvent(QPaintEvent* event)
	{
		Q_UNUSED(event);

		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing, true);
		painter.fillRect(rect(), kBackgroundColor);

		if (!graph_)
			return;

		DrawLinks(painter);
		for (const auto& node : graph_->nodes)
			DrawNode(painter, node);

		if (linking_ && link_from_)
		{
			const LinkKind kind = (link_from_kind_ == PortKind::kCommand)
					? LinkKind::kCommand : LinkKind::kSourceSink;
			QPen pen(kind == LinkKind::kCommand ? kCommandLinkColor : kDataLinkColor, 2.0, Qt::DashLine);
			painter.setPen(pen);
			painter.drawLine(PortPos(*link_from_, link_from_kind_), link_cursor_);
		}
	}

	void AquaSchemeDrawer::DrawLinks(QPainter& painter) const
	{
		for (const auto& link : graph_->links)
		{
			const SchemeNode* from = graph_->FindNode(link.from);
			const SchemeNode* to = graph_->FindNode(link.to);
			if (!from || !to)
				continue;

			const bool is_command = (link.kind == LinkKind::kCommand);
			QPen pen(is_command ? kCommandLinkColor : kDataLinkColor);
			pen.setWidthF(2.0);
			pen.setStyle(is_command ? Qt::DashLine : Qt::SolidLine);
			painter.setPen(pen);

			painter.drawLine(LinkAnchor(*from, link.kind, true), LinkAnchor(*to, link.kind, false));
		}
	}

	void AquaSchemeDrawer::DrawNode(QPainter& painter, const SchemeNode& node) const
	{
		const QRectF node_rect = NodeRect(node);

		QPainterPath path;
		path.addRoundedRect(node_rect, kNodeRadius, kNodeRadius);
		painter.fillPath(path, kNodeColor);
		painter.setPen(QPen(kNodeBorderColor, 2.0));
		painter.drawPath(path);

		qreal text_left = node_rect.left() + kPadding;
		if (!node.icon_path.empty())
		{
			const QPixmap icon(ToQString(node.icon_path));
			if (!icon.isNull())
			{
				const QRectF icon_rect(node_rect.left() + kPadding,
					node_rect.center().y() - kIconSize / 2.0, kIconSize, kIconSize);
				painter.drawPixmap(icon_rect.toRect(),
					icon.scaled(icon_rect.size().toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
				text_left = icon_rect.right() + kPadding;
			}
		}

		const QRectF text_rect(text_left, node_rect.top(),
			CloseRect(node).left() - text_left - kPadding, node_rect.height());
		painter.setPen(kTextColor);
		painter.drawText(text_rect, Qt::AlignVCenter | Qt::AlignLeft, ToQString(node.title));

		const QRectF close_rect = CloseRect(node);
		painter.setPen(QPen(kCloseColor, 2.0));
		painter.drawEllipse(close_rect.adjusted(1.0, 1.0, -1.0, -1.0));
		const QRectF cross = close_rect.adjusted(5.0, 5.0, -5.0, -5.0);
		painter.drawLine(cross.topLeft(), cross.bottomRight());
		painter.drawLine(cross.topRight(), cross.bottomLeft());

		const QPointF input = PortPos(node, PortKind::kInput);
		const QPointF output = PortPos(node, PortKind::kOutput);
		const QPointF command = PortPos(node, PortKind::kCommand);

		painter.setPen(QPen(kNodeBorderColor, 1.0));
		painter.setBrush(kInputPortColor);
		painter.drawEllipse(input, kPortRadius, kPortRadius);
		painter.setBrush(kOutputPortColor);
		painter.drawEllipse(output, kPortRadius, kPortRadius);
		painter.setBrush(kCommandPortColor);
		painter.drawEllipse(command, kPortRadius, kPortRadius);
		painter.setBrush(Qt::NoBrush);
	}

	SchemeNode* AquaSchemeDrawer::NodeAt(const QPoint& pos) const
	{
		if (!graph_)
			return nullptr;

		for (auto it = graph_->nodes.rbegin(); it != graph_->nodes.rend(); ++it)
		{
			if (NodeRect(*it).contains(pos))
				return &(*it);
		}
		return nullptr;
	}

	bool AquaSchemeDrawer::PortAt(const QPoint& pos, SchemeNode*& node, PortKind& kind) const
	{
		if (!graph_)
			return false;

		const qreal radius = kPortRadius + 4.0;
		for (auto it = graph_->nodes.rbegin(); it != graph_->nodes.rend(); ++it)
		{
			for (PortKind candidate : { PortKind::kInput, PortKind::kOutput, PortKind::kCommand })
			{
				if (QLineF(PortPos(*it, candidate), QPointF(pos)).length() <= radius)
				{
					node = &(*it);
					kind = candidate;
					return true;
				}
			}
		}
		return false;
	}

	void AquaSchemeDrawer::mousePressEvent(QMouseEvent* event)
	{
		if (event->button() != Qt::LeftButton || !graph_)
		{
			QWidget::mousePressEvent(event);
			return;
		}

		SchemeNode* port_node = nullptr;
		PortKind port_kind = PortKind::kOutput;
		if (PortAt(event->pos(), port_node, port_kind))
		{
			linking_ = true;
			link_from_ = port_node;
			link_from_kind_ = port_kind;
			link_cursor_ = QPointF(event->pos());
			update();
			return;
		}

		SchemeNode* node = NodeAt(event->pos());
		if (!node)
			return;

		if (CloseRect(*node).contains(event->pos()))
		{
			emit NodeDeleteRequested(ToQString(node->id));
			return;
		}

		dragging_id_ = ToQString(node->id);
		drag_offset_ = QPointF(event->pos()) - node->position;
		setCursor(Qt::ClosedHandCursor);
	}

	void AquaSchemeDrawer::mouseMoveEvent(QMouseEvent* event)
	{
		if (linking_)
		{
			link_cursor_ = QPointF(event->pos());
			update();
			return;
		}

		if (dragging_id_.isEmpty() || !graph_)
		{
			QWidget::mouseMoveEvent(event);
			return;
		}

		SchemeNode* node = graph_->FindNode(ToStdString(dragging_id_));
		if (!node)
			return;

		node->position = QPointF(event->pos()) - drag_offset_;
		if (node->position.x() < 0.0)
			node->position.setX(0.0);
		if (node->position.y() < 0.0)
			node->position.setY(0.0);
		update();
	}

	void AquaSchemeDrawer::mouseReleaseEvent(QMouseEvent* event)
	{
		if (linking_)
		{
			SchemeNode* target = nullptr;
			PortKind target_kind = PortKind::kOutput;
			if (PortAt(event->pos(), target, target_kind) && target != link_from_
				&& IsPortCompatible(link_from_kind_, target_kind))
			{
				SchemeNode* source = link_from_;
				SchemeNode* sink = target;
				if (link_from_kind_ == PortKind::kInput)
					std::swap(source, sink);

				const int kind = (link_from_kind_ == PortKind::kCommand)
						? static_cast<int>(LinkKind::kCommand)
						: static_cast<int>(LinkKind::kSourceSink);
				emit LinkCreateRequested(ToQString(source->id), ToQString(sink->id), kind);
			}

			linking_ = false;
			link_from_ = nullptr;
			update();
			return;
		}

		if (!dragging_id_.isEmpty())
		{
			dragging_id_.clear();
			unsetCursor();
			emit GraphChanged();
		}
		QWidget::mouseReleaseEvent(event);
	}

	void AquaSchemeDrawer::mouseDoubleClickEvent(QMouseEvent* event)
	{
		if (event->button() != Qt::LeftButton)
		{
			QWidget::mouseDoubleClickEvent(event);
			return;
		}

		SchemeNode* node = NodeAt(event->pos());
		if (node && !CloseRect(*node).contains(event->pos()))
			emit NodeDoubleClicked(ToQString(node->id));
	}

	void AquaSchemeDrawer::contextMenuEvent(QContextMenuEvent* event)
	{
		SchemeNode* node = NodeAt(event->pos());
		if (!node)
			return;

		QMenu menu(this);
		QAction* remove = menu.addAction(tr("Remove node"));
		if (menu.exec(event->globalPos()) == remove)
			emit NodeDeleteRequested(ToQString(node->id));
	}

	void AquaSchemeDrawer::dragEnterEvent(QDragEnterEvent* event)
	{
		if (event->mimeData()->hasFormat(QString::fromLatin1(kNodeMimeType)))
			event->acceptProposedAction();
		else
			event->ignore();
	}

	void AquaSchemeDrawer::dragMoveEvent(QDragMoveEvent* event)
	{
		if (event->mimeData()->hasFormat(QString::fromLatin1(kNodeMimeType)))
			event->acceptProposedAction();
		else
			event->ignore();
	}

	void AquaSchemeDrawer::dropEvent(QDropEvent* event)
	{
		if (!event->mimeData()->hasFormat(QString::fromLatin1(kNodeMimeType)))
		{
			event->ignore();
			return;
		}

		const int ark_type = event->mimeData()->data(QString::fromLatin1(kNodeMimeType)).toInt();
		emit NodeDropRequested(ark_type, QPointF(event->pos()));
		event->acceptProposedAction();
	}
}
