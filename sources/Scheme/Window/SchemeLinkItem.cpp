#include "SchemeLinkItem.h"

#include "SchemeNodeItem.h"
#include "SchemeStyle.h"

#include <QtGui/qpainter.h>
#include <QtGui/qpen.h>
#include <QtWidgets/qstyleoption.h>

namespace scheme
{
	SchemeLinkItem::SchemeLinkItem(SchemeNodeItem* from, SchemeNodeItem* to, LinkKind kind,
		QGraphicsItem* parent)
		: QGraphicsObject(parent)
		, from_(from)
		, to_(to)
		, kind_(kind)
	{
		setFlags(ItemIsSelectable);
		setAcceptedMouseButtons(Qt::LeftButton);
		setZValue(0.0);
		rect_ = ComputeRect();
	}

	QPointF SchemeLinkItem::FromAnchor() const
	{
		if (!from_)
			return QPointF();

		const SchemeNodeItem::Port port = (kind_ == LinkKind::kCommand)
			? SchemeNodeItem::Port::kCommand
			: SchemeNodeItem::Port::kOutput;
		return from_->mapToScene(from_->PortPos(port));
	}

	QPointF SchemeLinkItem::ToAnchor() const
	{
		if (!to_)
			return QPointF();

		const SchemeNodeItem::Port port = (kind_ == LinkKind::kCommand)
			? SchemeNodeItem::Port::kCommand
			: SchemeNodeItem::Port::kInput;
		return to_->mapToScene(to_->PortPos(port));
	}

	QRectF SchemeLinkItem::ComputeRect() const
	{
		QRectF rect(FromAnchor(), ToAnchor());
		rect = rect.normalized();
		const double margin = 8.0;
		return rect.adjusted(-margin, -margin, margin, margin);
	}

	QRectF SchemeLinkItem::boundingRect() const
	{
		return rect_;
	}

	QPainterPath SchemeLinkItem::shape() const
	{
		QPainterPath path;
		path.moveTo(FromAnchor());
		path.lineTo(ToAnchor());

		QPainterPathStroker stroker;
		stroker.setWidth(12.0);
		return stroker.createStroke(path);
	}

	void SchemeLinkItem::paint(QPainter* painter, const QStyleOptionGraphicsItem* option, QWidget* widget)
	{
		Q_UNUSED(option);
		Q_UNUSED(widget);

		const bool is_command = (kind_ == LinkKind::kCommand);
		QColor color = is_command ? style::kLinkCommand : style::kLinkData;
		if (isSelected())
			color = style::kLinkSelected;

		QPen pen(color);
		pen.setWidthF(isSelected() ? 3.0 : 2.0);
		pen.setStyle(is_command ? Qt::DashLine : Qt::SolidLine);
		pen.setCapStyle(Qt::RoundCap);

		painter->setRenderHint(QPainter::Antialiasing, true);
		painter->setPen(pen);
		painter->drawLine(FromAnchor(), ToAnchor());
	}

	void SchemeLinkItem::Sync()
	{
		prepareGeometryChange();
		rect_ = ComputeRect();
		update();
	}

	QString SchemeLinkItem::FromId() const
	{
		return from_ ? from_->NodeIdQ() : QString();
	}

	QString SchemeLinkItem::ToId() const
	{
		return to_ ? to_->NodeIdQ() : QString();
	}
}
