#include "ChartWaterfall.h"

#include "GUI/Tools/RangePanel.h"
#include "Utilities/aqua_log.h"

using namespace waterfall_core;
using namespace aqua_gui;

namespace
{
	const QString kSettingsGroup = QStringLiteral("waterfall");
}

ChartWaterfall::ChartWaterfall(QWidget* parent, std::shared_ptr<SelectionHolder> selection_holder)
	: ChartInterface(parent, selection_holder, ChartDomainType::kWaterfall)
	, tiler_(scale_info_)
{
	// Frequency horizontal, time vertical. The element sets the real ranges.
	SetHorizontalMinMaxBounds({ 0., 1. });
	SetHorizontalSuffix("MHz");
	SetVerticalMinMaxBounds({ 0., 10. }); // seconds
	SetVerticalSuffix("s");

	range_panel_ = new RangePanel(this);
	const Limits<double> range = LoadNormRange(kSettingsGroup);
	range_panel_->SetRange(range.low, range.high);
	scale_info_.power_bounds_.store(range_panel_->GetRange());
	connect(range_panel_, &RangePanel::RangeChanged, this, &ChartWaterfall::OnRangeChanged);
	range_panel_->show();
}

ChartWaterfall::~ChartWaterfall()
{
	AQUA_LOG_DEBUG(gui) << "ChartWaterfall Destroyed...";
}

void ChartWaterfall::DrawData(QPainter& painter, const bool need_fast)
{
	const auto& pixmap = tiler_.GetRelevantPixmap();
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

void ChartWaterfall::SetNormRange(const Limits<double>& range)
{
	if (!range_panel_)
		return;
	range_panel_->SetRange(range.low, range.high);
	ApplyNormRange(range_panel_->GetRange());
}

Limits<double> ChartWaterfall::GetNormRange() const
{
	return scale_info_.power_bounds_.load();
}

void ChartWaterfall::ApplyNormRange(const Limits<double>& range)
{
	scale_info_.power_bounds_.store(range);
	SaveNormRange(kSettingsGroup, range);
	tiler_.Refresh();
	update();
}

void ChartWaterfall::OnRangeChanged(double low, double high)
{
	ApplyNormRange({ low, high });
}

void ChartWaterfall::resizeEvent(QResizeEvent* e)
{
	ChartInterface::resizeEvent(e);
	LayoutRightMarginPanel(range_panel_);
}

void ChartWaterfall::ToggleScrollDirection()
{
	newest_at_top_ = !newest_at_top_;
	tiler_.ConfigureWaterfall(newest_at_top_);
	update();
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
