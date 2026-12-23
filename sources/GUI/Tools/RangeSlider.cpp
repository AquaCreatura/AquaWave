#include "RangeSlider.h"

#include <qevent.h>
#include <qpainter.h>

#include <algorithm>
#include <cmath>

namespace
{
	constexpr double kTrackThicknessPx = 6.;
	constexpr double kHandleRadiusPx   = 7.;
	constexpr double kHandleHoverPx    = 8.5;
	constexpr double kGrabDistancePx   = 12.;
}

RangeSlider::RangeSlider(Qt::Orientation orientation, QWidget* parent)
	: QWidget(parent)
	, orientation_(orientation)
{
	setMouseTracking(true);
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Expanding);
	if (orientation_ == Qt::Vertical)
		setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding);
	else
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void RangeSlider::SetBounds(double low, double high)
{
	if (high < low)
		std::swap(low, high);
	min_ = low;
	max_ = high;
	if (max_ <= min_)
		max_ = min_ + 1.;
	SetRange(low_, high_);
}

void RangeSlider::SetRange(double low, double high)
{
	if (high < low)
		std::swap(low, high);
	const double gap = MinGap();
	low  = std::clamp(low,  min_, max_);
	high = std::clamp(high, min_, max_);
	if (low > high - gap)
	{
		low = high - gap;
		if (low < min_)
		{
			low = min_;
			high = std::min(max_, low + gap);
		}
	}
	const bool changed = (low != low_) || (high != high_);
	low_  = low;
	high_ = high;
	if (changed)
		update();
}

double RangeSlider::MinGap() const
{
	const double span = max_ - min_;
	if (span <= 0.)
		return 0.;
	return std::clamp(min_gap_ > 0. ? min_gap_ : span * 0.005, 0., span);
}

QSize RangeSlider::sizeHint() const
{
	const int handle = static_cast<int>(kHandleRadiusPx * 2 + 12);
	if (orientation_ == Qt::Vertical)
		return QSize(handle, 140);
	return QSize(180, handle);
}

QSize RangeSlider::minimumSizeHint() const
{
	const int handle = static_cast<int>(kHandleRadiusPx * 2 + 8);
	if (orientation_ == Qt::Vertical)
		return QSize(handle, 60);
	return QSize(80, handle);
}

QRectF RangeSlider::TrackRect() const
{
	const double margin = kHandleRadiusPx + 2.;
	const double half = kTrackThicknessPx / 2.;
	if (orientation_ == Qt::Vertical)
	{
		const double cx = width() / 2.;
		return QRectF(cx - half, margin, kTrackThicknessPx, std::max(1., height() - 2. * margin));
	}
	const double cy = height() / 2.;
	return QRectF(margin, cy - half, std::max(1., width() - 2. * margin), kTrackThicknessPx);
}

double RangeSlider::PosFromValue(double value) const
{
	const QRectF track = TrackRect();
	const double t = (max_ > min_) ? std::clamp((value - min_) / (max_ - min_), 0., 1.) : 0.;
	if (orientation_ == Qt::Vertical)
		return track.bottom() - t * track.height();
	return track.left() + t * track.width();
}

double RangeSlider::ValueFromPos(double pos) const
{
	const QRectF track = TrackRect();
	double t = 0.;
	if (orientation_ == Qt::Vertical)
		t = (track.height() > 0.) ? (track.bottom() - pos) / track.height() : 0.;
	else
		t = (track.width() > 0.) ? (pos - track.left()) / track.width() : 0.;
	t = std::clamp(t, 0., 1.);
	return min_ + t * (max_ - min_);
}

double RangeSlider::AxisPos(const QPoint& point) const
{
	return (orientation_ == Qt::Vertical) ? double(point.y()) : double(point.x());
}

void RangeSlider::paintEvent(QPaintEvent*)
{
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing, true);

	const QRectF track = TrackRect();
	const double radius = kTrackThicknessPx / 2.;

	// Groove.
	painter.setPen(Qt::NoPen);
	painter.setBrush(QColor(120, 120, 120, 80));
	painter.drawRoundedRect(track, radius, radius);

	// Selected span.
	const double pLow  = PosFromValue(low_);
	const double pHigh = PosFromValue(high_);
	QRectF active;
	if (orientation_ == Qt::Vertical)
		active = QRectF(track.left(), pHigh, track.width(), std::max(0., pLow - pHigh));
	else
		active = QRectF(pLow, track.top(), std::max(0., pHigh - pLow), track.height());
	const QColor accent = palette().color(QPalette::Highlight).isValid()
		? palette().color(QPalette::Highlight) : QColor(64, 140, 230);
	painter.setBrush(accent);
	painter.drawRoundedRect(active, radius, radius);

	// Handles.
	auto drawHandle = [&](double pos, bool hovered) {
		const QPointF centre = (orientation_ == Qt::Vertical)
			? QPointF(track.center().x(), pos) : QPointF(pos, track.center().y());
		const double r = hovered ? kHandleHoverPx : kHandleRadiusPx;
		painter.setPen(QPen(accent, 2.));
		painter.setBrush(hovered ? QColor(255, 255, 255) : QColor(238, 241, 246));
		painter.drawEllipse(centre, r, r);
	};
	drawHandle(pLow, hover_handle_ == 1 || active_handle_ == 1);
	drawHandle(pHigh, hover_handle_ == 2 || active_handle_ == 2);
}

void RangeSlider::mousePressEvent(QMouseEvent* event)
{
	if (event->button() != Qt::LeftButton)
	{
		QWidget::mousePressEvent(event);
		return;
	}
	const double pos = AxisPos(event->pos());
	const double dLow  = std::abs(pos - PosFromValue(low_));
	const double dHigh = std::abs(pos - PosFromValue(high_));
	if (std::min(dLow, dHigh) <= kGrabDistancePx)
	{
		// Drag one handle; keep the grab offset so it does not jump under the cursor.
		active_handle_ = (dLow <= dHigh) ? 1 : 2;
		drag_offset_ = pos - PosFromValue(active_handle_ == 1 ? low_ : high_);
	}
	else
	{
		// Drag the whole range (not by its ends).
		active_handle_ = 3;
		drag_offset_ = pos - PosFromValue(low_);
	}
	update();
	event->accept();
}

void RangeSlider::mouseMoveEvent(QMouseEvent* event)
{
	if (active_handle_ != 0)
	{
		if (event->buttons() & Qt::LeftButton)
			SetActiveFromPos(AxisPos(event->pos()) - drag_offset_);
		event->accept();
		return;
	}
	UpdateHover(event->pos());
	QWidget::mouseMoveEvent(event);
}

void RangeSlider::mouseReleaseEvent(QMouseEvent* event)
{
	if (event->button() == Qt::LeftButton)
	{
		active_handle_ = 0;
		update();
		event->accept();
		return;
	}
	QWidget::mouseReleaseEvent(event);
}

void RangeSlider::leaveEvent(QEvent* event)
{
	if (hover_handle_ != 0)
	{
		hover_handle_ = 0;
		unsetCursor();
		update();
	}
	QWidget::leaveEvent(event);
}

void RangeSlider::SetActiveFromPos(double pos)
{
	const double value = ValueFromPos(pos);
	const double gap = MinGap();
	double new_low = low_;
	double new_high = high_;
	if (active_handle_ == 1)
		new_low = std::clamp(value, min_, high_ - gap);
	else if (active_handle_ == 2)
		new_high = std::clamp(value, low_ + gap, max_);
	else if (active_handle_ == 3)
	{
		const double span = high_ - low_;
		new_low = std::clamp(value, min_, max_ - span);
		new_high = new_low + span;
	}
	if (new_low == low_ && new_high == high_)
		return;
	low_ = new_low;
	high_ = new_high;
	update();
	emit RangeChanged(low_, high_);
}

void RangeSlider::UpdateHover(const QPoint& point)
{
	const double pos = AxisPos(point);
	const double dLow  = std::abs(pos - PosFromValue(low_));
	const double dHigh = std::abs(pos - PosFromValue(high_));
	int hovered = 0;
	if (std::min(dLow, dHigh) <= kGrabDistancePx)
		hovered = (dLow <= dHigh) ? 1 : 2;
	else if (pos >= std::min(PosFromValue(low_), PosFromValue(high_)) &&
	         pos <= std::max(PosFromValue(low_), PosFromValue(high_)))
		hovered = 3; // between the handles: drag the whole range
	if (hovered != hover_handle_)
	{
		hover_handle_ = hovered;
		if (hovered == 3)
			setCursor(Qt::SizeAllCursor);
		else if (hovered != 0)
			setCursor(orientation_ == Qt::Vertical ? Qt::SizeVerCursor : Qt::SizeHorCursor);
		else
			setCursor(Qt::ArrowCursor);
		update();
	}
}
