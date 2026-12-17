#include "ChartWaterfall.h"

#include "Utilities/aqua_log.h"

#include <QSpinBox>
#include <QLabel>
#include <QSignalBlocker>
#include <QSlider>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>
#include <cmath>

using namespace waterfall_core;
using namespace aqua_gui;

// Time (total period of the visible window) range shown by the panel controls.
static constexpr double kPeriodMinSec = 5.0;
static constexpr double kPeriodMaxSec = 300.0;
static constexpr int    kPeriodSteps  = 2950; // 0.1 s resolution across the range

ChartWaterfall::ChartWaterfall(QWidget* parent, std::shared_ptr<SelectionHolder> selection_holder)
	: ChartInterface(parent, selection_holder, ChartDomainType::kWaterfall)
	, tiler_(scale_info_)
{
	// Frequency horizontal, time vertical. The element sets the real ranges.
	SetHorizontalMinMaxBounds({ 0., 1. });
	SetHorizontalSuffix("MHz");
	// The right strip keeps the standard margin width (the waterfall sits directly
	// under the spectrum, so the frequency axes must line up); the period panel
	// overlays the fixed time axis that used to live there.
	SetVerticalMinMaxBounds({ 0., duration_sec_ }); // seconds
	SetVerticalSuffix("s");
	BuildPeriodPanel();
}

ChartWaterfall::~ChartWaterfall()
{
	AQUA_LOG_DEBUG(gui) << "ChartWaterfall Destroyed...";
}

void ChartWaterfall::DrawData(QPainter& painter, const bool need_fast)
{
	const auto& pixmap = tiler_.GetRelevantPixmap(need_fast);
	if (pixmap.isNull())
		return;
	painter.drawPixmap(0, 0, pixmap);
}

void ChartWaterfall::PushData(const draw_data& data)
{
	// Feed the tile directly; the waterfall keeps its own circular time rows.
	tiler_.SetData(data);
}

void ChartWaterfall::ClearData()
{
	tiler_.Reset();
}

void ChartWaterfall::SetVerticalMinMaxBounds(const Limits<double>& vert_bounds)
{
	ChartInterface::SetVerticalMinMaxBounds(vert_bounds);
	tiler_.Reset();
}

void ChartWaterfall::SetHorizontalMinMaxBounds(const Limits<double>& hor_bounds)
{
	ChartInterface::SetHorizontalMinMaxBounds(hor_bounds);
	tiler_.Reset();
}

void ChartWaterfall::SetFftOrder(int fft_order)
{
	scale_info_.n_fft_ = 1 << fft_order;
	tiler_.Reset();
}

void ChartWaterfall::SetDuration(double seconds)
{
	ApplyPeriod(seconds);
}

void ChartWaterfall::ToggleScrollDirection()
{
	newest_at_top_ = !newest_at_top_;
	tiler_.ConfigureWaterfall(duration_sec_, newest_at_top_);
	update();
}

// Apply a new total period. ConfigureWaterfall only re-stores duration_sec_ on the
// tiles (their row-advance model measures elapsed time against the current value),
// so no reset and no forced repaint are needed: the running stream simply starts
// spawning rows at the new rate, and existing history stays put. The panel controls
// are kept in sync with the applied value.
void ChartWaterfall::ApplyPeriod(double seconds)
{
	duration_sec_ = std::clamp(seconds, kPeriodMinSec, kPeriodMaxSec);
	// Reflect the value on the controls immediately (cheap, no tiler work).
	if (period_slider_)
	{
		QSignalBlocker blocker(period_slider_);
		const double ratio = (duration_sec_ - kPeriodMinSec) / (kPeriodMaxSec - kPeriodMinSec);
		period_slider_->setValue(static_cast<int>(std::lround(ratio * kPeriodSteps)));
	}
	if (period_spin_)
	{
		QSignalBlocker blocker(period_spin_);
		period_spin_->setValue(static_cast<int>(std::lround(duration_sec_)));
	}
	// Debounce the tiler reconfigure so dragging the slider stays glitch-free.
	if (period_delayed_)
		period_delayed_->Call([this]() { tiler_.ConfigureWaterfall(duration_sec_, newest_at_top_); });
	else
		tiler_.ConfigureWaterfall(duration_sec_, newest_at_top_);
}

void ChartWaterfall::BuildPeriodPanel()
{
	// Debouncer for live slider drags (same idea as the Scope FFT delay).
	period_delayed_ = std::make_unique<utility_aqua::DelayedCaller>(200, true, this);

	period_panel_ = new QWidget(this);
	// Opaque so the fixed time axis it replaces does not show through the gaps.
	period_panel_->setAutoFillBackground(true);

	auto* box = new QVBoxLayout(period_panel_);
	box->setContentsMargins(2, 4, 2, 4);
	box->setSpacing(6);

	auto* title = new QLabel(tr("Time"), period_panel_);
	title->setAlignment(Qt::AlignHCenter);

	period_slider_ = new QSlider(Qt::Vertical, period_panel_);
	period_slider_->setRange(0, kPeriodSteps);
	period_slider_->setPageStep(kPeriodSteps / 10);
	// Longer time window toward the top.
	period_slider_->setInvertedAppearance(true);
	period_slider_->setInvertedControls(true);

	period_spin_ = new QSpinBox(period_panel_);
	period_spin_->setRange(static_cast<int>(kPeriodMinSec), static_cast<int>(kPeriodMaxSec));
	period_spin_->setSingleStep(1);
	period_spin_->setSuffix(QStringLiteral(" s"));
	period_spin_->setButtonSymbols(QAbstractSpinBox::NoButtons); // no arrows in the narrow strip
	period_spin_->setAlignment(Qt::AlignHCenter);
	period_spin_->setKeyboardTracking(false);

	box->addWidget(title);
	box->addStretch(1);
	box->addWidget(period_slider_, 1);
	box->addStretch(1);
	box->addWidget(period_spin_);

	connect(period_slider_, &QSlider::valueChanged, this, [this](int v) {
		const double ratio = static_cast<double>(v) / static_cast<double>(kPeriodSteps);
		ApplyPeriod(kPeriodMinSec + ratio * (kPeriodMaxSec - kPeriodMinSec));
	});
	connect(period_spin_, QOverload<int>::of(&QSpinBox::valueChanged), this, [this](int v) {
		ApplyPeriod(static_cast<double>(v));
	});

	ApplyPeriod(duration_sec_); // seed the controls from the current period
	period_panel_->show();
	period_panel_->raise();
}

void ChartWaterfall::LayoutPeriodPanel()
{
	if (!period_panel_)
		return;
	// Sit in the right margin strip: from the chart's right edge to the widget edge,
	// spanning the chart height (above the bottom frequency axis).
	const int chart_w = scale_info_.pix_info_.chart_size_px.hor;
	const int chart_h = scale_info_.pix_info_.chart_size_px.vert;
	const int strip_w = width() - chart_w;
	if (strip_w <= 0 || chart_h <= 0)
	{
		period_panel_->hide();
		return;
	}
	period_panel_->setGeometry(chart_w, 0, strip_w, chart_h);
	period_panel_->show();
	period_panel_->raise();
}

void ChartWaterfall::resizeEvent(QResizeEvent* e)
{
	ChartInterface::resizeEvent(e); // updates scale_info_ / control frame first
	LayoutPeriodPanel();
}

void ChartWaterfall::keyPressEvent(QKeyEvent* e)
{
	// 'D' flips the scroll direction (newest at top <-> bottom).
	if (e->key() == Qt::Key_D)
	{
		ToggleScrollDirection();
		return;
	}
	ChartInterface::keyPressEvent(e);
}
