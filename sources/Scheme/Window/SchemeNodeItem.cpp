#include "SchemeNodeItem.h"

#include "SchemeScene.h"
#include "SchemeStyle.h"
#include "Scheme/SchemeCatalog.h"
#include "Utilities/ThemeManager.h"

#include <QtCore/qcoreapplication.h>
#include <QtCore/qfile.h>
#include <QtCore/qfileinfo.h>
#include <QtCore/qline.h>
#include <QtCore/qtextstream.h>
#include <QtCore/qmimedata.h>
#include <QtGui/qfontmetrics.h>
#include <QtGui/qpainter.h>
#include <QtGui/qpainterpath.h>
#include <QtGui/qpen.h>
#include <QtGui/qicon.h>
#include <QtWidgets/qgraphicssceneevent.h>
#include <QtWidgets/qstyleoption.h>
#include <QPointer>

#include <algorithm>
#include <cmath>

namespace scheme
{
	namespace
	{
		// Outward normal of a port. Used as the curve tangent at that anchor:
		// horizontal for data ports (input/output), vertical for command ports.
		QPointF PortNormal(SchemeNodeItem::Port port)
		{
			switch (port)
			{
			case SchemeNodeItem::Port::kInput:	return QPointF(-1.0, 0.0);
			case SchemeNodeItem::Port::kOutput:	return QPointF(1.0, 0.0);
			case SchemeNodeItem::Port::kCommand:return QPointF(0.0, 1.0);
			default:							return QPointF(1.0, 0.0);
			}
		}
	}

	SchemePalette::SchemePalette(QWidget* parent)
		: QListWidget(parent)
	{
		setDragEnabled(true);
		setDragDropMode(QAbstractItemView::DragOnly);
		setSelectionMode(QAbstractItemView::SingleSelection);
		setIconSize(QSize(18, 18));
		setSpacing(1);
		for (const auto& descriptor : ArkCatalog())
		{
			QListWidgetItem* item = new QListWidgetItem(this);
			item->setText(QString::fromUtf8(descriptor.title));
			item->setData(Qt::UserRole, static_cast<int>(descriptor.type));
			// Remember the base (theme-independent) icon path so it can be
			// re-resolved to the light/dark variant when the theme changes.
			item->setData(Qt::UserRole + 1, QString::fromUtf8(descriptor.icon_path));
			item->setToolTip(tr("Drag onto the scheme or double-click to add"));
			item->setSizeHint(QSize(0, 26));
		}
		RefreshIcons();

		// Re-theme the palette icons live when the app theme switches.
		QPointer<SchemePalette> self(this);
		aqua::ThemeManager::instance().addListener([self](aqua::Theme) {
			if (self)
				self->RefreshIcons();
		});

		connect(this, &QListWidget::itemDoubleClicked, this,
			[this](QListWidgetItem* item) {
				if (item)
					emit NodeRequested(item->data(Qt::UserRole).toInt());
			});
	}

	void SchemePalette::RefreshIcons()
	{
		const aqua::ThemeManager& theme = aqua::ThemeManager::instance();
		for (int i = 0; i < count(); ++i)
		{
			QListWidgetItem* row = this->item(i);
			if (!row)
				continue;
			const QString base = row->data(Qt::UserRole + 1).toString();
			if (base.isEmpty())
			{
				row->setIcon(QIcon());
				continue;
			}
			row->setIcon(theme.themedIconSet(base));
		}
	}

	QMimeData* SchemePalette::mimeData(const QList<QListWidgetItem*> items) const
	{
		if (items.isEmpty())
			return nullptr;

		QMimeData* mime = new QMimeData();
		mime->setData(QString::fromLatin1(kNodeMimeType),
			QByteArray::number(items.first()->data(Qt::UserRole).toInt()));
		return mime;
	}

	SchemeNodeItem::SchemeNodeItem(const SchemeNode& node, QGraphicsItem* parent)
		: QGraphicsObject(parent)
		, id_(node.id)
		, title_(node.title)
	{
		setFlags(ItemIsSelectable | ItemIsMovable | ItemSendsGeometryChanges);
		setAcceptedMouseButtons(Qt::LeftButton);
		setZValue(1.0);

		font_.setPointSizeF(style::kFontPointSize);
		base_icon_path_ = node.icon_path;
		ReloadIcon();
	}

	void SchemeNodeItem::ReloadIcon()
	{
		icon_ = QPixmap();
		if (base_icon_path_.empty())
			return;

		// Resolve the light/dark variant for the active theme; themedIcon falls
		// back to the base path when no variant exists.
		const QString path = aqua::ThemeManager::instance().themedIcon(ToQString(base_icon_path_));
		icon_ = QPixmap(path);
		if (!icon_.isNull())
			icon_ = icon_.scaled(static_cast<int>(style::kIconSize),
				static_cast<int>(style::kIconSize), Qt::KeepAspectRatio, Qt::SmoothTransformation);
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

	SchemeNodeItem::Port SchemeLinkItem::FromPort() const
	{
		return (kind_ == LinkKind::kCommand)
			? SchemeNodeItem::Port::kCommand
			: SchemeNodeItem::Port::kOutput;
	}

	SchemeNodeItem::Port SchemeLinkItem::ToPort() const
	{
		return (kind_ == LinkKind::kCommand)
			? SchemeNodeItem::Port::kCommand
			: SchemeNodeItem::Port::kInput;
	}

	QPointF SchemeLinkItem::FromAnchor() const
	{
		if (!from_)
			return QPointF();

		return from_->mapToScene(from_->PortPos(FromPort()));
	}

	QPointF SchemeLinkItem::ToAnchor() const
	{
		if (!to_)
			return QPointF();

		return to_->mapToScene(to_->PortPos(ToPort()));
	}

	QPainterPath SchemeLinkItem::BuildPath(const QPointF& from, SchemeNodeItem::Port from_port,
		const QPointF& to, SchemeNodeItem::Port to_port)
	{
		QPainterPath path;
		path.moveTo(from);

		const QPointF from_normal = PortNormal(from_port);
		const QPointF to_normal = PortNormal(to_port);

		const double dx = std::abs(to.x() - from.x());
		const double dy = std::abs(to.y() - from.y());

		// Control-point length: half the separation along the tangent axis,
		// clamped so nearly-aligned nodes still get a soft S/loop and far nodes
		// do not balloon.
		const auto tangent_length = [dx, dy](const QPointF& normal)
		{
			const bool horizontal = (normal.x() != 0.0);
			const double span = horizontal ? dx : dy;
			const double min_len = horizontal ? 30.0 : 40.0;
			const double max_len = 160.0;
			return std::clamp(span * 0.5, min_len, max_len);
		};

		const QPointF c1 = from + from_normal * tangent_length(from_normal);
		const QPointF c2 = to + to_normal * tangent_length(to_normal);

		path.cubicTo(c1, c2, to);
		return path;
	}

	QRectF SchemeLinkItem::ComputeRect() const
	{
		const QPainterPath path = BuildPath(FromAnchor(), FromPort(), ToAnchor(), ToPort());
		const double margin = 8.0;
		return path.boundingRect().adjusted(-margin, -margin, margin, margin);
	}

	QRectF SchemeLinkItem::boundingRect() const
	{
		return rect_;
	}

	QPainterPath SchemeLinkItem::shape() const
	{
		QPainterPathStroker stroker;
		stroker.setWidth(12.0);
		return stroker.createStroke(BuildPath(FromAnchor(), FromPort(), ToAnchor(), ToPort()));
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
		painter->setBrush(Qt::NoBrush);
		painter->drawPath(BuildPath(FromAnchor(), FromPort(), ToAnchor(), ToPort()));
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
