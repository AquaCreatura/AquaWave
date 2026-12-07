#include "SchemeNodeItem.h"

#include "SchemeScene.h"
#include "SchemeStyle.h"

#include <QtCore/qline.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qpen.h>
#include <QtWidgets/qgraphicssceneevent.h>
#include <QtWidgets/qstyleoption.h>

namespace scheme
{
	SchemeNodeItem::SchemeNodeItem(const SchemeNode& node, QGraphicsItem* parent)
		: QGraphicsObject(parent)
		, id_(node.id)
		, title_(node.title)
	{
		setFlags(ItemIsSelectable | ItemIsMovable | ItemSendsGeometryChanges);
		setAcceptedMouseButtons(Qt::LeftButton);
		setZValue(1.0);

		font_.setPointSizeF(style::kFontPointSize);

		if (!node.icon_path.empty())
		{
			icon_ = QPixmap(ToQString(node.icon_path));
			if (!icon_.isNull())
				icon_ = icon_.scaled(static_cast<int>(style::kIconSize),
					static_cast<int>(style::kIconSize), Qt::KeepAspectRatio, Qt::SmoothTransformation);
		}
	}

	QString SchemeNodeItem::NodeIdQ() const
	{
		return ToQString(id_);
	}

	QRectF SchemeNodeItem::boundingRect() const
	{
		const double margin = style::kPortRadius + 2.0;
		return QRectF(-margin, -margin,
			style::kNodeWidth + 2.0 * margin, style::kNodeHeight + 2.0 * margin);
	}

	QPointF SchemeNodeItem::PortPos(Port port) const
	{
		const QRectF body(0.0, 0.0, style::kNodeWidth, style::kNodeHeight);
		switch (port)
		{
		case Port::kInput:	return QPointF(body.left(), body.center().y());
		case Port::kOutput:	return QPointF(body.right(), body.center().y());
		case Port::kCommand:return QPointF(body.center().x(), body.bottom());
		default:			return body.center();
		}
	}

	SchemeNodeItem::Port SchemeNodeItem::PortAt(const QPointF& local_pos) const
	{
		const double radius = style::kPortRadius + 4.0;
		if (QLineF(PortPos(Port::kInput), local_pos).length() <= radius)
			return Port::kInput;
		if (QLineF(PortPos(Port::kOutput), local_pos).length() <= radius)
			return Port::kOutput;
		if (QLineF(PortPos(Port::kCommand), local_pos).length() <= radius)
			return Port::kCommand;
		return Port::kNone;
	}

	void SchemeNodeItem::paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget)
	{
		Q_UNUSED(option);
		Q_UNUSED(widget);

		painter->setRenderHint(QPainter::Antialiasing, true);

		const QRectF body(0.0, 0.0, style::kNodeWidth, style::kNodeHeight);

		QPainterPath path;
		path.addRoundedRect(body, style::kNodeRadius, style::kNodeRadius);
		painter->fillPath(path, style::kNodeFill);
		painter->setPen(QPen(isSelected() ? style::kNodeBorderSelected : style::kNodeBorder,
			isSelected() ? 2.5 : 1.5));
		painter->drawPath(path);

		qreal text_left = body.left() + style::kPadding;
		if (!icon_.isNull())
		{
			const QRectF icon_rect(body.left() + style::kPadding,
				body.center().y() - style::kIconSize / 2.0, style::kIconSize, style::kIconSize);
			painter->drawPixmap(icon_rect.toRect(), icon_);
			text_left = icon_rect.right() + style::kPadding;
		}

		const QRectF text_rect(text_left, body.top(),
			body.right() - text_left - style::kPadding, body.height());
		painter->setPen(style::kText);
		painter->setFont(font_);
		const QString elided = QFontMetrics(font_).elidedText(ToQString(title_),
			Qt::ElideRight, static_cast<int>(text_rect.width()));
		painter->drawText(text_rect, Qt::AlignVCenter | Qt::AlignLeft, elided);

		painter->setPen(QPen(style::kNodeBorder, 1.0));
		painter->setBrush(style::kPortInput);
		painter->drawEllipse(PortPos(Port::kInput), style::kPortRadius, style::kPortRadius);
		painter->setBrush(style::kPortOutput);
		painter->drawEllipse(PortPos(Port::kOutput), style::kPortRadius, style::kPortRadius);
		painter->setBrush(style::kPortCommand);
		painter->drawEllipse(PortPos(Port::kCommand), style::kPortRadius, style::kPortRadius);
		painter->setBrush(Qt::NoBrush);
	}

	QVariant SchemeNodeItem::itemChange(GraphicsItemChange change, const QVariant& value)
	{
		if (change == ItemPositionChange)
		{
			QPointF position = value.toPointF();
			if (position.x() < 0.0)
				position.setX(0.0);
			if (position.y() < 0.0)
				position.setY(0.0);
			return position;
		}

		if (change == ItemPositionHasChanged)
		{
			moved_ = true;
			emit PositionChanged(this);
		}

		return QGraphicsObject::itemChange(change, value);
	}

	void SchemeNodeItem::mousePressEvent(QGraphicsSceneMouseEvent* event)
	{
		if (event->button() == Qt::LeftButton)
		{
			const Port port = PortAt(event->pos());
			if (port != Port::kNone)
			{
				if (auto* scheme_scene = qobject_cast<SchemeScene*>(scene()))
				{
					scheme_scene->BeginLink(this, port, event->scenePos());
					event->accept();
					return;
				}
			}
		}

		moved_ = false;
		QGraphicsObject::mousePressEvent(event);
	}

	void SchemeNodeItem::mouseReleaseEvent(QGraphicsSceneMouseEvent* event)
	{
		QGraphicsObject::mouseReleaseEvent(event);

		if (event->button() == Qt::LeftButton && moved_)
		{
			moved_ = false;
			emit MoveFinished();
		}
	}

	void SchemeNodeItem::mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event)
	{
		if (event->button() == Qt::LeftButton)
			emit DoubleClicked(NodeIdQ());

		QGraphicsObject::mouseDoubleClickEvent(event);
	}
}
