#include "ChartWaterfall.h"

#include "Utilities/aqua_log.h"

using namespace waterfall_core;
using namespace aqua_gui;

ChartWaterfall::ChartWaterfall(QWidget* parent, std::shared_ptr<SelectionHolder> selection_holder)
	: ChartInterface(parent, selection_holder, ChartDomainType::kWaterfall)
	, tiler_(scale_info_)
{
	// Frequency horizontal, time vertical. The element sets the real ranges.
	SetHorizontalMinMaxBounds({ 0., 1. });
	SetHorizontalSuffix("MHz");
	SetVerticalMinMaxBounds({ 0., 10. }); // seconds
	SetVerticalSuffix("s");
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
	tiler_.ConfigureWaterfall(seconds, newest_at_top_);
}

void ChartWaterfall::ToggleScrollDirection()
{
	newest_at_top_ = !newest_at_top_;
	tiler_.ConfigureWaterfall(10., newest_at_top_);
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
