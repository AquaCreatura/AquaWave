#pragma once

#include "Scheme/SchemeDefs.h"

#include <QtCore/qpoint.h>
#include <QtCore/qstring.h>
#include <QtGui/qfont.h>
#include <QtGui/qpixmap.h>
#include <QtWidgets/qgraphicsitem.h>

#include <string>

namespace scheme
{
	// A single ark drawn on the scheme canvas. It is a QGraphicsObject so it can
	// emit signals (position/move/double-click) that the scene forwards to the
	// logic layer.
	class SchemeNodeItem : public QGraphicsObject
	{
		Q_OBJECT
	public:
		enum { Type = UserType + 1 };
		enum class Port { kNone, kInput, kOutput, kCommand };

		explicit SchemeNodeItem(const SchemeNode& node, QGraphicsItem* parent = nullptr);

		int type() const override { return Type; }

		QRectF boundingRect() const override;
		void paint(QPainter* painter, const QStyleOptionGraphicsItem* option,
			QWidget* widget = nullptr) override;

		const std::string& NodeId() const { return id_; }
		QString NodeIdQ() const;

		QPointF PortPos(Port port) const;
		Port PortAt(const QPointF& local_pos) const;

	signals:
		void PositionChanged(SchemeNodeItem* item);
		void MoveFinished();
		void DoubleClicked(const QString& node_id);

	protected:
		QVariant itemChange(GraphicsItemChange change, const QVariant& value) override;
		void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
		void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;
		void mouseDoubleClickEvent(QGraphicsSceneMouseEvent* event) override;

	private:
		std::string	id_;
		std::string	title_;
		QPixmap		icon_;
		QFont		font_;
		bool		moved_ = false;
	};
}
