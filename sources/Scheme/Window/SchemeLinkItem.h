#pragma once

#include "Scheme/SchemeDefs.h"

#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtGui/qpainterpath.h>
#include <QtWidgets/qgraphicsitem.h>

namespace scheme
{
	class SchemeNodeItem;

	// A connection between two nodes. It is a QGraphicsObject so it can take
	// part in selection; it never owns the nodes it points at.
	class SchemeLinkItem : public QGraphicsObject
	{
	public:
		enum { Type = UserType + 2 };

		SchemeLinkItem(SchemeNodeItem* from, SchemeNodeItem* to, LinkKind kind,
			QGraphicsItem* parent = nullptr);

		int type() const override { return Type; }

		QRectF boundingRect() const override;
		QPainterPath shape() const override;
		void paint(QPainter* painter, const QStyleOptionGraphicsItem* option,
			QWidget* widget = nullptr) override;

		LinkKind Kind() const { return kind_; }
		QString FromId() const;
		QString ToId() const;

		// Recomputes geometry after an endpoint node moved.
		void Sync();

	private:
		QPointF FromAnchor() const;
		QPointF ToAnchor() const;
		QRectF  ComputeRect() const;

		SchemeNodeItem*	from_ = nullptr;
		SchemeNodeItem*	to_ = nullptr;
		LinkKind		kind_ = LinkKind::kSourceSink;
		QRectF			rect_;
	};
}
