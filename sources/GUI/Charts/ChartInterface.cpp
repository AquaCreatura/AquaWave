#include "ChartInterface.h"

#include "GUI/Tools/ChartMinimap.h"
#include "GUI/Tools/Chart tiler/ChartTiler.h"
#include "GUI/Tools/gui_worker.h"
#include "Utilities/ThemeManager.h"

#include <QPointer>
#include <QDebug>
#include <cmath>

ChartInterface::ChartInterface(QWidget* parent, std::shared_ptr<SelectionHolder> selection_holder, ChartDomainType passed_domain) :
    QWidget(parent), scale_info_(passed_domain), axis_man_(scale_info_), bg_image_(scale_info_), selection_drawer_(scale_info_),
	mouse_man_(scale_info_)
{ 
	power_man_.EnableAdaptiveMode(true);
	selection_drawer_.SetHolder(selection_holder);
    this->setMouseTracking(true);
    SetHorizontalMinMaxBounds({0, 1});
    SetHorizontalSuffix("counts");
	SetVerticalSuffix("power");
    connect(&redraw_timer_, &QTimer::timeout, this, QOverload<>::of(&ChartInterface::update));

    // Single base artwork; ImageBG tints it lighter (light theme) / darker (dark theme).
    SetBackgroundImage(":/AquaWave/sources/GUI/External/background/cutted_clouds.jpg");

	// Follow the active theme and update live on switch. ThemeManager removes the
	// listener automatically when this widget is destroyed (owner = this).
	aqua::ThemeManager::instance().addListener(this, [this](aqua::Theme t) { EnableDarkMode(t == aqua::Theme::Dark); });
	EnableDarkMode(aqua::ThemeManager::instance().isDark());
	layout_ = new QVBoxLayout(this);
}

ChartInterface::~ChartInterface()
{
	bg_image_.Shutdown();
	axis_man_.Shutdown();
	// Drop our observer from the shared SelectionHolder. The holder outlives
	// individual charts (shared by the Spectral Viewer and its sibling charts), so
	// a stale observer left behind references a destroyed widget -> heap corruption
	// at teardown. Same lifetime rule as the ThemeManager listener.
	if (sel_holder_ && sel_observer_id_ >= 0)
		sel_holder_->RemoveObserver(sel_observer_id_);
}

bool ChartInterface::SetBackgroundImage(const QString & image_path)
{
    const bool res_of_init  = bg_image_.InitImage(image_path);
    return res_of_init;
}

void ChartInterface::SetBackgroundImages(const QString& dark_path, const QString& light_path)
{
	bg_image_.SetImagePaths(dark_path, light_path);
}

void ChartInterface::SetVerticalMinMaxBounds(const Limits<double>& vertical_bounds)
{
    auto& cur_min_max = scale_info_.val_info_.min_max_bounds.vert;
    if (cur_min_max == vertical_bounds) return;

    cur_min_max = vertical_bounds;
    scale_info_.val_info_.view_bounds.vert = vertical_bounds;
    scale_info_.val_info_.bound_history.clear(); // outer range changed: drop any Enter boundaries
    scale_info_.val_info_.map_bounds = scale_info_.val_info_.min_max_bounds;
}

void ChartInterface::SetHorizontalMinMaxBounds(const Limits<double>& hor_bounds)
{
    auto& cur_val_info = scale_info_.val_info_.min_max_bounds.hor;
    if (cur_val_info == hor_bounds) return;

    cur_val_info = hor_bounds;
    scale_info_.val_info_.view_bounds.hor = hor_bounds;
    power_man_.SetNewViewBounds(hor_bounds);
    scale_info_.val_info_.bound_history.clear(); // outer range changed: drop any Enter boundaries
    scale_info_.val_info_.map_bounds = scale_info_.val_info_.min_max_bounds;
}

void ChartInterface::SetHorizontalSuffix(const QString & suffix)
{
    //Only axis pixmap should be redrawn
    axis_man_.InitHorizontal(suffix);
}


void ChartInterface::SetVerticalSuffix(const QString & suffix)
{
    //Only axis pixmap should be redrawn
    axis_man_.InitVertical(suffix);
}





void ChartInterface::SetSelectionHolder(std::shared_ptr<SelectionHolder> selection_holder)
{
	selection_drawer_.SetHolder(selection_holder);

	// Re-register as an observer so a selection made on any sibling chart repaints
	// this one immediately (shared holder, instant response).
	if (sel_holder_ && sel_observer_id_ >= 0)
		sel_holder_->RemoveObserver(sel_observer_id_);
	sel_holder_ = selection_holder;
	sel_observer_id_ = -1;
	if (sel_holder_)
	{
		QPointer<ChartInterface> self(this);
		sel_observer_id_ = sel_holder_->AddObserver([self]() { if (self) self->update(); });
	}
}

void ChartInterface::ActivateChart(bool do_activate)
{
	if (do_activate)
		redraw_timer_.start(50);
	else
		redraw_timer_.stop();
}

aqua_gui::ChartScaleInfo const & ChartInterface::GetScaleInfo()
{
	return scale_info_;
}
void ChartInterface::SetControlButtons(QWidget * passed)
{
	ctrl_frame_ = passed;
	ctrl_frame_->setParent(this);
	ctrl_frame_->show();
	ctrl_frame_->setWindowOpacity(0.2);
	UpdateControlButtonPositions();

}
void ChartInterface::EnableMinimap(ChartTiler& tiler)
{
	if (minimap_)
		return;
	scale_info_.val_info_.map_bounds = scale_info_.val_info_.min_max_bounds;
	minimap_ = new ChartMinimap(this, tiler, scale_info_);
	minimap_->show();
}

void ChartInterface::mousePressEvent(QMouseEvent* mouse_event)
{
	mouse_event_type type;
	if (mouse_event->button() == Qt::LeftButton) {
		type = mouse_event_type::kPressedLeft;
	}
	else if (mouse_event->button() == Qt::RightButton) {
		type = mouse_event_type::kPressedRight;
	}
	else {
		return;
	}

	selection_drawer_.EditableEvent(mouse_event->pos(), type);
	mouse_man_.MouseEvent(mouse_event->pos(), type);

	setCursor(mouse_man_.GetCursor());
}

void ChartInterface::mouseMoveEvent(QMouseEvent* mouse_event)
{
	// A drag (pan) changes view_bounds inside the mouse handler; capture the
	// frequency window before so we can broadcast it to sibling charts afterwards
	// (the spectrum <-> spectrogram/waterfall must stay in sync while dragging too,
	// not only on wheel / Enter / Backspace).
	const Limits<double> freq_before = GetFreqViewBoundsMhz();

	selection_drawer_.EditableEvent(mouse_event->pos(), mouse_event_type::kMove);
	mouse_man_.MouseEvent(mouse_event->pos(), mouse_event_type::kMove);

	setCursor(mouse_man_.GetCursor());

	if (!syncing_freq_)
	{
		const Limits<double> freq_after = GetFreqViewBoundsMhz();
		if (freq_after != freq_before)
			emit FreqViewChanged(freq_after);
	}

	update();
	setFocus();
}

void ChartInterface::mouseReleaseEvent(QMouseEvent* mouse_event)
{
	mouse_event_type type;
	if (mouse_event->button() == Qt::LeftButton) {
		type = mouse_event_type::kReleasedLeft;
	}
	else if (mouse_event->button() == Qt::RightButton) {
		type = mouse_event_type::kReleasedRight;
	}
	else {
		return;
	}

	selection_drawer_.EditableEvent(mouse_event->pos(), type);
	mouse_man_.MouseEvent(mouse_event->pos(), type);

	// После отпускания правой кнопки курсор должен стать открытой рукой
	setCursor(mouse_man_.GetCursor());

	if (mouse_event->button() == Qt::LeftButton) {
		if (selection_drawer_.GetHolder()->GetSelection().is_finished) {
			emit SelectionIsReady();
		}
	}
}

void ChartInterface::wheelEvent(QWheelEvent* wheel_event)
{
	const int wheel_delta = !wheel_event->pixelDelta().isNull() ? wheel_event->pixelDelta().y() : wheel_event->angleDelta().y();

	const Limits<double> freq_before = GetFreqViewBoundsMhz();
    if (aqua_gui::ZoomFromWheelDelta(scale_info_, wheel_delta, wheel_event->pos()))
    {
        update();
        // If the zoom touched the frequency axis, broadcast the new range so the
        // sibling charts (spectrum <-> spectrogram/waterfall) stay consistent.
        if (!syncing_freq_)
        {
            const Limits<double> freq_after = GetFreqViewBoundsMhz();
            if (freq_after != freq_before)
                emit FreqViewChanged(freq_after);
        }
    }
}

// Which physical axis carries frequency for this chart's domain.
Limits<double> ChartInterface::GetFreqViewBoundsMhz() const
{
	const auto& vb = scale_info_.val_info_.view_bounds;
	return (scale_info_.val_info_.domain_type == ChartDomainType::kTimeFrequency)
		? vb.vert : vb.hor;
}

void ChartInterface::SetFreqViewBoundsMhz(const Limits<double>& freq_mhz)
{
	if (freq_mhz.delta() <= 0.)
		return;
	const bool vert_freq = (scale_info_.val_info_.domain_type == ChartDomainType::kTimeFrequency);
	auto& view = vert_freq ? scale_info_.val_info_.view_bounds.vert : scale_info_.val_info_.view_bounds.hor;
	const auto& base = vert_freq ? scale_info_.val_info_.min_max_bounds.vert : scale_info_.val_info_.min_max_bounds.hor;

	// Clamp the incoming range to this chart's own frequency span.
	Limits<double> clamped{ std::max(freq_mhz.low, base.low), std::min(freq_mhz.high, base.high) };
	if (clamped.delta() <= 0.)
		return;

	syncing_freq_ = true;
	view = clamped;
	syncing_freq_ = false;
	update();
}

void ChartInterface::resizeEvent(QResizeEvent * resize_event)
{   
	UpdateWidgetSizeInfo();
	UpdateControlButtonPositions();
}

void ChartInterface::paintEvent(QPaintEvent * paint_event)
{
	

    UpdateWidgetSizeInfo();     //if widget size was changed
    
    QPainter new_frame_painter(this);
	//Выставляем закруглённые края
	{
		new_frame_painter.setRenderHint(QPainter::Antialiasing, true);
		QPainterPath path;
		path.addRoundedRect(rect(), 10, 10);
		new_frame_painter.setClipPath(path);
	}
	if (!CheckChartValidation(new_frame_painter))
		return;



	//Для ЛЧМ не используем; у водопада вертикальная ось - время, не мощность
	const auto domain = scale_info_.val_info_.domain_type;
	if (domain != ChartDomainType::kTimeFrequency && domain != ChartDomainType::kWaterfall)
		aqua_gui::AdaptVertPowerBounds(scale_info_);

    //Background Image
    {
        bg_image_.DrawImage(new_frame_painter);
    }
    //Axis + Grid
    {
        axis_man_.DrawAxis(new_frame_painter);
    }
    //Data
    {
		const bool need_optimised = mouse_man_.IsMovingMouse() && !axis_man_.IsUserActionMode();
        DrawData(new_frame_painter, need_optimised);
    }
    //Selection
    {
		selection_drawer_.DrawSelections(new_frame_painter);
    }
    //Mouse Pos
    {
		mouse_man_.Draw(new_frame_painter);
    }
}

void ChartInterface::leaveEvent(QEvent * event)
{
	QWidget::leaveEvent(event);
	setCursor(Qt::ArrowCursor);
	mouse_man_.SetWidgetInsideState(false);
}

void ChartInterface::enterEvent(QEvent * event)
{
	QWidget::enterEvent(event);
	setCursor(mouse_man_.GetCursor());
	mouse_man_.SetWidgetInsideState(true);
}

// True when the visible window already fills the current hard boundary.
bool ChartInterface::ViewAtBoundary() const
{
	const auto& view = scale_info_.val_info_.view_bounds;
	const auto& base = scale_info_.val_info_.min_max_bounds;
	const double eps = 1e-9;
	auto same = [&](const Limits<double>& a, const Limits<double>& b) {
		if (b.delta() == 0.) return true; // axis not used by this chart
		return std::abs(a.low - b.low) <= eps * std::abs(b.delta()) &&
			   std::abs(a.high - b.high) <= eps * std::abs(b.delta());
	};
	return same(view.hor, base.hor) && same(view.vert, base.vert);
}

// Enter: freeze the selection as a new hard scan range (SDR). The previous range is
// remembered so Back can roll back, and wheel zoom-out is clamped to the boundary.
// For a file source (hard_scan_range_ == false) Enter only zooms the view, so the
// wheel can still reach the full band.
void ChartInterface::ApplyScanRangeFromSelection()
{
	auto sel_hv = selection_drawer_.GetHolder()->GetHorVert(scale_info_);
	const bool has_hor = sel_hv.hor.delta() != 0.;
	const bool has_vert = sel_hv.vert.delta() != 0. &&
		(scale_info_.val_info_.domain_type == ChartDomainType::kTimeFrequency);
	if (!has_hor && !has_vert)
		return;

	if (hard_scan_range_)
	{
		scale_info_.val_info_.bound_history.push_back(scale_info_.val_info_.min_max_bounds);
		if (has_hor)  scale_info_.val_info_.min_max_bounds.hor  = sel_hv.hor;
		if (has_vert) scale_info_.val_info_.min_max_bounds.vert = sel_hv.vert;
		// Zoom straight into the new boundary.
		scale_info_.val_info_.view_bounds = scale_info_.val_info_.min_max_bounds;
		scale_info_.val_info_.map_bounds = scale_info_.val_info_.min_max_bounds;
	}
	else
	{
		// File source: zoom the view only; min_max_bounds (and thus the wheel limit)
		// stay at the full band.
		if (has_hor)  scale_info_.val_info_.view_bounds.hor  = sel_hv.hor;
		if (has_vert) scale_info_.val_info_.view_bounds.vert = sel_hv.vert;
		scale_info_.val_info_.map_bounds = scale_info_.val_info_.view_bounds; // масштаб этого ENTER-зума
	}
	selection_drawer_.GetHolder()->ClearSelection();
}

// Back: first snap the view to the boundary we created with Enter; a second
// press destroys that boundary and rolls back to the previous range.
void ChartInterface::RollbackScanRange()
{
	if (!ViewAtBoundary())
	{
		// Not yet at the boundary: snap to it.
		scale_info_.val_info_.view_bounds = scale_info_.val_info_.min_max_bounds;
		scale_info_.val_info_.map_bounds = scale_info_.val_info_.min_max_bounds;
		return;
	}
	if (!scale_info_.val_info_.bound_history.empty())
	{
		scale_info_.val_info_.min_max_bounds = scale_info_.val_info_.bound_history.back();
		scale_info_.val_info_.bound_history.pop_back();
		scale_info_.val_info_.view_bounds = scale_info_.val_info_.min_max_bounds;
	}
	else
	{
		// File source: Enter zoomed only the view - Back returns to the full band.
		scale_info_.val_info_.view_bounds = scale_info_.val_info_.min_max_bounds;
	}
	scale_info_.val_info_.map_bounds = scale_info_.val_info_.min_max_bounds;
}

// Adopt a sibling's scan-range change without re-emitting (loop-guarded).
void ChartInterface::ApplyScanRangeMhz(const Limits<double>& freq_mhz, bool is_enter)
{
	if (!hard_scan_range_)
		return; // file source: no hard range to mirror (view sync already handles it)

	if (is_enter)
	{
		scale_info_.val_info_.bound_history.push_back(scale_info_.val_info_.min_max_bounds);
		scale_info_.val_info_.min_max_bounds.hor = freq_mhz;
	}
	else if (!scale_info_.val_info_.bound_history.empty())
	{
		scale_info_.val_info_.min_max_bounds = scale_info_.val_info_.bound_history.back();
		scale_info_.val_info_.bound_history.pop_back();
	}
	else
	{
		scale_info_.val_info_.min_max_bounds.hor = freq_mhz;
	}
	scale_info_.val_info_.view_bounds.hor = scale_info_.val_info_.min_max_bounds.hor;
	scale_info_.val_info_.map_bounds = scale_info_.val_info_.min_max_bounds;

	syncing_scan_ = true;
	update();
	syncing_scan_ = false;
}

void ChartInterface::keyPressEvent(QKeyEvent * e)
{
	const Limits<double> freq_before = GetFreqViewBoundsMhz();
	const Limits<double> scan_before = scale_info_.val_info_.min_max_bounds.hor;
	bool changed = false;
	bool entered = false;
	if (e->key() == Qt::Key_Return) //Zoom in / set scan range
	{
		ApplyScanRangeFromSelection();
		changed = true;
		entered = true;
	}
	else if (e->key() == Qt::Key_Backspace) //Zoom out / roll back scan range
	{
		RollbackScanRange();
		changed = true;
	}

	// Enter/Backspace change the frequency window immediately, so broadcast the
	// new range to the sibling charts right away. Without this the spectrum would
	// re-scale while the spectrogram/waterfall kept their old range until the next
	// wheel event (the exact desync the main prompt, point 6.1, asks to remove).
	if (changed && !syncing_freq_)
	{
		const Limits<double> freq_after = GetFreqViewBoundsMhz();
		if (freq_after != freq_before)
			emit FreqViewChanged(freq_after);
		// Sync the hard scan range (min_max_bounds.hor) so linked charts clamp the
		// wheel identically. Only meaningful for hard-range (SDR) charts.
		const Limits<double> scan_after = scale_info_.val_info_.min_max_bounds.hor;
		if (hard_scan_range_ && scan_after != scan_before && !syncing_scan_)
			emit ScanRangeChanged(scan_after, entered);
		update();
	}

	QWidget::keyPressEvent(e);

}


void ChartInterface::UpdateWidgetSizeInfo()
{
    aqua_gui::HV_Info<int> cur_size = {this->width(), this->height()};
    auto        &pix_info = scale_info_.pix_info_;
    //if data is not changed - go away (don't touch anything)
    if(pix_info.widget_size_px == cur_size) return;

    // Margins are always constant (never grow with label size or shrink to zero).
    static const HV_Info<int> need_margin_px{ 50, 30 };
    pix_info.margin_px = need_margin_px;
    pix_info.widget_size_px = cur_size;
    pix_info.chart_size_px  = {
        std::max(1, pix_info.widget_size_px.hor - pix_info.margin_px.hor),
        std::max(1, pix_info.widget_size_px.vert - pix_info.margin_px.vert)
    };
}

void ChartInterface::DrawTilerPixmap(QPainter& painter, ChartTiler& tiler)
{
    const QPixmap& pixmap = tiler.GetRelevantPixmap();
    if (pixmap.isNull())
        return;

    const auto& chart_px = scale_info_.pix_info_.chart_size_px;
    const auto& view = scale_info_.val_info_.view_bounds;
    HorVerLim<double> frame_view;
    const bool has_view = tiler.GetFrameView(frame_view);
    if (!has_view || pixmap.width() <= 0 || pixmap.height() <= 0 ||
        frame_view.hor.delta() <= 0. || frame_view.vert.delta() <= 0. ||
        view.hor.delta() <= 0. || view.vert.delta() <= 0. ||
        frame_view == view)
    {
        painter.drawPixmap(0, 0, pixmap);
        return;
    }

    // Старый кадр соответствовал frame_view; пересчитываем его прямоугольник под
    // текущий view: drag -> сдвиг, zoom -> масштаб (fast transform, без сглаживания).
    const double w = chart_px.hor;
    const double h = chart_px.vert;
    const double pw = pixmap.width();
    const double ph = pixmap.height();
    const double sx = (frame_view.hor.delta() / view.hor.delta()) * (w / pw);
    const double sy = (frame_view.vert.delta() / view.vert.delta()) * (h / ph);
    double dx = (frame_view.hor.low - view.hor.low) / view.hor.delta() * w;
    double dy = (view.vert.high - frame_view.vert.high) / view.vert.delta() * h;
    if (std::abs(sx - 1.) < 1e-9 && std::abs(sy - 1.) < 1e-9)
    {
        dx = std::round(dx);
        dy = std::round(dy);
    }

    painter.save();
    painter.setClipRect(QRectF(0., 0., w, h));
    painter.setRenderHint(QPainter::SmoothPixmapTransform, false);
    painter.drawPixmap(QRectF(dx, dy, pw * sx, ph * sy), pixmap, QRectF(pixmap.rect()));
    painter.restore();
}

void ChartInterface::LayoutRightMarginPanel(QWidget* panel)
{
	if (!panel)
		return;
	const int chart_w = scale_info_.pix_info_.chart_size_px.hor;
	const int chart_h = scale_info_.pix_info_.chart_size_px.vert;
	const int strip_w = width() - chart_w;
	if (strip_w <= 0 || chart_h <= 0)
	{
		panel->hide();
		return;
	}
	panel->setGeometry(chart_w, 0, strip_w, chart_h);
	panel->show();
	panel->raise();
}

bool ChartInterface::CheckChartValidation(QPainter& painter)
{
	auto &view_bounds = scale_info_.val_info_.view_bounds;
	bool val_bounds_valid = (view_bounds.hor.delta() > 1.e-6) && (view_bounds.vert.delta() > 1.e-6) &&
									std::isfinite(view_bounds.hor.delta()) && std::isfinite(view_bounds.vert.delta());
	if (!val_bounds_valid) {
		QPixmap pix(":/AquaWave/sources/GUI/External/BaseImages/AquaWaveBG.jpg");

		// Центрируем pixmap в widget
		QSize scaledSize = pix.size().scaled(size(), Qt::KeepAspectRatioByExpanding);
		QPoint pos((width() - scaledSize.width()) / 2,
			(height() - scaledSize.height()) / 2);

		painter.drawPixmap(pos.x(), pos.y(),
			scaledSize.width(), scaledSize.height(),
			pix);
		return false;
	}
	return true;
}

void ChartInterface::OnTimeoutRedraw()
{
    update();
}

void ChartInterface::UpdateControlButtonPositions()
{
	if (!ctrl_frame_ || ctrl_frame_->parentWidget() != this)
		return;

	ctrl_frame_->move((width()/ 2) * 0, (scale_info_.pix_info_.chart_size_px.vert - ctrl_frame_->height())*1);
	ctrl_frame_->adjustSize();
	ctrl_frame_->setVisible(scale_info_.pix_info_.chart_size_px.vert > 100);
}

void ChartInterface::EnableDarkMode(const bool is_dark)
{
	selection_drawer_.EnableDarkMode(is_dark);
	mouse_man_.EnableDarkMode(is_dark);
	axis_man_.EnableDarkMode(is_dark);
	bg_image_.EnableDarkMode(is_dark);
	update();
}
