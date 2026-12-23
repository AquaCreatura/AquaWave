#pragma once
// Double-ended range slider (two handles) for vertical or horizontal use.
//
// The value domain is [min, max]; the handles select [low, high] inside it.
// Vertical orientation puts the maximum at the top, horizontal at the right.

#include <qwidget.h>

#include <algorithm>

class RangeSlider : public QWidget
{
	Q_OBJECT
public:
	explicit RangeSlider(Qt::Orientation orientation, QWidget* parent = nullptr);

	// Value domain the handles move in.
	void SetBounds(double low, double high);
	double GetMin() const { return min_; }
	double GetMax() const { return max_; }

	// Selected sub-range; clamped to bounds and kept low <= high - min gap.
	void SetRange(double low, double high);
	double GetLow() const { return low_; }
	double GetHigh() const { return high_; }

	// Minimum distance between the handles (0 = default 0.5% of the bounds span).
	void SetMinGap(double gap) { min_gap_ = std::max(0., gap); }

	Qt::Orientation GetOrientation() const { return orientation_; }

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

signals:
	void RangeChanged(double low, double high);

protected:
	void paintEvent(QPaintEvent* event) override;
	void mousePressEvent(QMouseEvent* event) override;
	void mouseMoveEvent(QMouseEvent* event) override;
	void mouseReleaseEvent(QMouseEvent* event) override;
	void leaveEvent(QEvent* event) override;

private:
	QRectF TrackRect() const;
	double PosFromValue(double value) const;
	double ValueFromPos(double pos) const;
	double AxisPos(const QPoint& point) const;
	void SetActiveFromPos(double pos);
	void UpdateHover(const QPoint& point);
	double MinGap() const;

	Qt::Orientation orientation_;
	double min_{ 0. };
	double max_{ 1. };
	double low_{ 0. };
	double high_{ 1. };
	double min_gap_{ 0. };
	int    active_handle_{ 0 }; // 0 none, 1 low, 2 high
	int    hover_handle_{ 0 };
	double drag_offset_{ 0. };
};
