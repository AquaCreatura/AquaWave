#include "ChartInterface.h"

#include "GUI/Tools/gui_worker.h"
#include "Utilities/ThemeManager.h"

#include <QPointer>

ChartInterface::ChartInterface(QWidget* parent, std::shared_ptr<SelectionHolder> selection_holder, ChartDomainType passed_domain) :
    QWidget(parent), scale_info_(passed_domain), axis_man_(scale_info_), bg_image_(scale_info_), selection_drawer_(scale_info_),
	mouse_man_(scale_info_)
{ 
	power_man_.EnableAdaptiveMode(true);
	selection_drawer_.SetHolder(selection_holder);
    // Our widget params
    this->setMouseTracking(true);
    // Set min max values for our chart
    SetHorizontalMinMaxBounds({0, 1});
    SetHorizontalSuffix("counts");
	SetVerticalSuffix("power");
    connect(&redraw_timer_, &QTimer::timeout, this, QOverload<>::of(&ChartInterface::update));

    // Single base artwork; ImageBG tints it lighter (light theme) / darker (dark theme).
    SetBackgroundImage(":/AquaWave/sources/GUI/External/background/cutted_clouds.jpg");

	// Follow the active theme and update live on switch.
	QPointer<ChartInterface> self(this);
	aqua::ThemeManager::instance().addListener([self](aqua::Theme t) { if (self) self->EnableDarkMode(t == aqua::Theme::Dark); });
	EnableDarkMode(aqua::ThemeManager::instance().isDark());
	layout_ = new QVBoxLayout(this);
}

ChartInterface::~ChartInterface()
{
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
    // Если ничего не изменилось — выходим
    if (cur_min_max == vertical_bounds) return;

    cur_min_max = vertical_bounds;
    scale_info_.val_info_.view_bounds.vert = vertical_bounds;
}

// Установка границ по горизонтали
void ChartInterface::SetHorizontalMinMaxBounds(const Limits<double>& hor_bounds)
{
    auto& cur_val_info = scale_info_.val_info_.min_max_bounds.hor;
    // Если ничего не изменилось — выходим
    if (cur_val_info == hor_bounds) return;

    cur_val_info = hor_bounds;
    scale_info_.val_info_.view_bounds.hor = hor_bounds;
    power_man_.SetNewViewBounds(hor_bounds);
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

	// Обновляем курсор после обработки (может стать ClosedHandCursor)
	setCursor(mouse_man_.GetCursor());
}

void ChartInterface::mouseMoveEvent(QMouseEvent* mouse_event)
{
	selection_drawer_.EditableEvent(mouse_event->pos(), mouse_event_type::kMove);
	mouse_man_.MouseEvent(mouse_event->pos(), mouse_event_type::kMove);

	// Обновляем курсор в зависимости от состояния панорамирования
	setCursor(mouse_man_.GetCursor());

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

    if (aqua_gui::ZoomFromWheelDelta(scale_info_, wheel_delta, wheel_event->pos()))
    {
        update();
    }
}

void ChartInterface::resizeEvent(QResizeEvent * resize_event)
{   
	UpdateWidgetSizeInfo();
	UpdateControlButtonPositions();
    //resize_event->
    //this->setFixedSize(resize_event->size());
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



	//Для ЛЧМ не используем
	if (scale_info_.val_info_.domain_type != ChartDomainType::kTimeFrequency)
		aqua_gui::AdaptVertPowerBounds(scale_info_);

    //Background Image
    {
        //Draw our background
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
	QWidget::leaveEvent(event); // вызов базового метода
	setCursor(Qt::ArrowCursor);
	mouse_man_.SetWidgetInsideState(false);
}

void ChartInterface::enterEvent(QEvent * event)
{
	QWidget::enterEvent(event);
	setCursor(mouse_man_.GetCursor());
	mouse_man_.SetWidgetInsideState(true);
}

void ChartInterface::ZoomToSelection(const bool is_zoom_in)
{
	if (is_zoom_in) {
		auto sel_hv = selection_drawer_.GetHolder()->GetHorVert(scale_info_);
		if (sel_hv.hor.delta()) scale_info_.val_info_.view_bounds.hor = sel_hv.hor;
		if (sel_hv.vert.delta() && (scale_info_.val_info_.domain_type == ChartDomainType::kTimeFrequency)) scale_info_.val_info_.view_bounds.vert = sel_hv.vert;
		selection_drawer_.GetHolder()->ClearSelection();
	}
	else {
		scale_info_.val_info_.view_bounds = scale_info_.val_info_.min_max_bounds;
	}
}

void ChartInterface::keyPressEvent(QKeyEvent * e)
{
	if (e->key() == Qt::Key_Return) //Zoom in
	{
		ZoomToSelection(true);
	}
	else if (e->key() == Qt::Key_Backspace) //Zoom Out
	{
		ZoomToSelection(false);
	}

	QWidget::keyPressEvent(e);

}


void ChartInterface::UpdateWidgetSizeInfo()
{
    aqua_gui::HV_Info<int> cur_size = {this->width(), this->height()};
    auto        &pix_info = scale_info_.pix_info_;
    //if data is not changed - go away (don't touch anything)
    if(pix_info.widget_size_px == cur_size) return;

	if(cur_size.hor > 0)
	{
		static const HV_Info<int> need_margin_px{ 50, 30 };

		if (double(need_margin_px.hor) / cur_size.hor > 0.1)
			pix_info.margin_px.hor = 0;
		else if (pix_info.margin_px.hor == 0) pix_info.margin_px.hor = need_margin_px.hor;

		if (double(need_margin_px.vert) / cur_size.vert > 0.3)
			pix_info.margin_px.vert = 0;
		else if (pix_info.margin_px.vert == 0) pix_info.margin_px.vert = need_margin_px.vert;
	}

    pix_info.widget_size_px = cur_size;
    pix_info.chart_size_px  = pix_info.widget_size_px  - pix_info.margin_px;    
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
	//ctrl_frame_->move(0,0);
}

void ChartInterface::EnableDarkMode(const bool is_dark)
{
	selection_drawer_.EnableDarkMode(is_dark);
	mouse_man_.EnableDarkMode(is_dark);
	axis_man_.EnableDarkMode(is_dark);
	bg_image_.EnableDarkMode(is_dark);
	update();
}
