#include "Utilities/aqua_log.h"
#include "SpgChart.h"

#include "GUI/Tools/RangePanel.h"
#include "GUI/Tools/ChartMinimap.h"

#include <qshortcut.h>

using namespace spg_core;
using namespace aqua_gui;

namespace
{
	const QString kSettingsGroup = QStringLiteral("spg");
}

ChartSPG::ChartSPG(QWidget * parrent, std::shared_ptr<SelectionHolder> selection_holder):
    ChartInterface(parrent, selection_holder, ChartDomainType::kTimeFrequency), tiler_(scale_info_)
{
    SetHorizontalMinMaxBounds({0, 1});
    SetHorizontalSuffix("counts");

    SetVerticalSuffix("power");

	range_panel_ = new RangePanel(this);
	const Limits<double> range = LoadNormRange(kSettingsGroup);
	range_panel_->SetRange(range.low, range.high);
	scale_info_.power_bounds_.store(range_panel_->GetRange());
	connect(range_panel_, &RangePanel::RangeChanged, this, &ChartSPG::OnRangeChanged);
	range_panel_->show();

	auto* shortcut = new QShortcut(QKeySequence(Qt::CTRL | Qt::Key_T), this);
	connect(shortcut, &QShortcut::activated, this, &ChartSPG::ChangeTimeDomain);
	EnableMinimap(tiler_);
}

ChartSPG::~ChartSPG()
{
	if (minimap_)
		minimap_->Shutdown();
	AQUA_LOG_DEBUG(gui) << "ChartSPG Destroyed...";
}

void ChartSPG::DrawData(QPainter & passed_painter, const bool need_fast)
{
	auto relevant_pixmap = tiler_.GetRelevantPixmap();
	if (relevant_pixmap.isNull()) return;
	passed_painter.drawPixmap(0, 0, relevant_pixmap);
}

void ChartSPG::PushData(const draw_data & passed_data)
{
	((draw_data&)passed_data).time_pos *= scale_info_.val_info_.min_max_bounds.hor.delta();

	tiler_.SetData(passed_data);

	((draw_data&)passed_data).time_pos /= scale_info_.val_info_.min_max_bounds.hor.delta();
}

void spg_core::ChartSPG::ClearData()
{
	tiler_.Reset();
}


void ChartSPG::SetVerticalMinMaxBounds(const Limits<double>& vert_bounds)
{
    ChartInterface::SetVerticalMinMaxBounds(vert_bounds);
	tiler_.Reset();
}

void ChartSPG::SetHorizontalMinMaxBounds(const Limits<double>& hor_bounds)
{
	if (!is_counts_mode_) ChangeTimeDomain();
	scale_info_.val_info_.max_zoom_koeffs.hor = std::max(2., hor_bounds.delta() / 1000);
	ChartInterface::SetHorizontalMinMaxBounds(hor_bounds);	
	tiler_.Reset();
}

void spg_core::ChartSPG::SetFftOrder(int fft_order)
{
	scale_info_.n_fft_ = 1 << fft_order;
	scale_info_.val_info_.max_zoom_koeffs.vert = std::max(1., scale_info_.n_fft_ / 20.);
	tiler_.Reset();
}

ChartTiler const & spg_core::ChartSPG::GetTiler() const
{
	return tiler_;
}

void spg_core::ChartSPG::SetNormRange(const Limits<double>& range)
{
	if (!range_panel_)
		return;
	range_panel_->SetRange(range.low, range.high);
	ApplyNormRange(range_panel_->GetRange());
}

Limits<double> spg_core::ChartSPG::GetNormRange() const
{
	return scale_info_.power_bounds_.load();
}

void spg_core::ChartSPG::ApplyNormRange(const Limits<double>& range)
{
	scale_info_.power_bounds_.store(range);
	SaveNormRange(kSettingsGroup, range);
	tiler_.Refresh();
	update();
}

void spg_core::ChartSPG::OnRangeChanged(double low, double high)
{
	ApplyNormRange({ low, high });
}

void spg_core::ChartSPG::resizeEvent(QResizeEvent* e)
{
	ChartInterface::resizeEvent(e);
	LayoutRightMarginPanel(range_panel_);
}

void spg_core::ChartSPG::ChangeTimeDomain()
{
	const auto need_count_mode = !is_counts_mode_;
	auto& min_max = scale_info_.val_info_.min_max_bounds;
	const double freq_bounds_hz = min_max.vert.delta() * 1e6;
	const double multiply_koeff = need_count_mode ? freq_bounds_hz : 1. / freq_bounds_hz;
	min_max.hor  = min_max.hor * multiply_koeff;
	scale_info_.val_info_.view_bounds.hor = scale_info_.val_info_.view_bounds.hor * multiply_koeff;
	scale_info_.val_info_.map_bounds.hor = scale_info_.val_info_.map_bounds.hor * multiply_koeff;

	is_counts_mode_ = need_count_mode;
	if (is_counts_mode_) scale_info_.val_info_.max_zoom_koeffs.hor = std::max(2., min_max.hor.delta() / 1000);
	
	SetHorizontalSuffix(is_counts_mode_ ? "counts" : "time");
}
