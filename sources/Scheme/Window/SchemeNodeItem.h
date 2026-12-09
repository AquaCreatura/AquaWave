#pragma once

#include "Scheme/SchemeDefs.h"

#include <QtCore/qmimedata.h>
#include <QtCore/qpoint.h>
#include <QtCore/qrect.h>
#include <QtCore/qstring.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qfont.h>
#include <QtGui/qpixmap.h>
#include <QtWidgets/qgraphicsitem.h>
#include <QtWidgets/qlistwidget.h>

#include <string>

namespace scheme
{
	// Drag-and-drop palette: a list of available arks, one row per ark.
	class SchemePalette : public QListWidget
	{
		Q_OBJECT
	public:
		explicit SchemePalette(QWidget* parent = nullptr);

		// Re-resolve every row's icon for the active theme (light/dark variant).
		void RefreshIcons();

	signals:
		void NodeRequested(int ark_type);

	protected:
		QMimeData* mimeData(const QList<QListWidgetItem*> items) const override;
	};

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

		// Re-resolve the node's icon for the active theme (light/dark variant).
		void ReloadIcon();

	signals:
		void PositionChanged(SchemeNodeItem* item);
		void MoveFinished();

	protected:
		QVariant itemChange(GraphicsItemChange change, const QVariant& value) override;
		void mousePressEvent(QGraphicsSceneMouseEvent* event) override;
		void mouseReleaseEvent(QGraphicsSceneMouseEvent* event) override;

	private:
		std::string	id_;
		std::string	title_;
		std::string	base_icon_path_;
		QPixmap		icon_;
		QFont		font_;
		bool		moved_ = false;
	};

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

		// Builds the smooth cubic path between two ports. The tangent at each
		// anchor follows the port normal, so a data link leaves/enters the node
		// horizontally and a command link leaves/enters it vertically. Shared
		// with the scene's in-progress link preview.
		static QPainterPath BuildPath(const QPointF& from, SchemeNodeItem::Port from_port,
			const QPointF& to, SchemeNodeItem::Port to_port);

		// Recomputes geometry after an endpoint node moved.
		void Sync();

	private:
		QPointF FromAnchor() const;
		QPointF ToAnchor() const;
		SchemeNodeItem::Port FromPort() const;
		SchemeNodeItem::Port ToPort() const;
		QRectF  ComputeRect() const;

		SchemeNodeItem*	from_ = nullptr;
		SchemeNodeItem*	to_ = nullptr;
		LinkKind		kind_ = LinkKind::kSourceSink;
		QRectF			rect_;
	};
}
