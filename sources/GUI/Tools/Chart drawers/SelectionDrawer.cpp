#include "SelectionDrawer.h"

#include "GUI/Tools/gui_worker.h"
#include "Utilities/parse_tools.h"

using namespace aqua_gui;

//============================ SelectionHolder ================================
selection_info aqua_gui::SelectionHolder::GetSelection()
{
	return cur_sel_;
}

void aqua_gui::SelectionHolder::ClearSelection()
{
	cur_sel_.power_bounds.high = cur_sel_.power_bounds.low;
	cur_sel_.time_bounds.high = cur_sel_.time_bounds.low;
	cur_sel_.freq_bounds.high = cur_sel_.freq_bounds.low;
	Notify();
}

void aqua_gui::SelectionHolder::UpdateSelection(selection_info sel_info)
{
	cur_sel_ = sel_info;
	Notify();
}

int aqua_gui::SelectionHolder::AddObserver(Observer cb)
{
	const int id = next_observer_id_++;
	observers_.emplace_back(id, std::move(cb));
	return id;
}

void aqua_gui::SelectionHolder::RemoveObserver(int id)
{
	observers_.erase(std::remove_if(observers_.begin(), observers_.end(),
		[id](const auto& p) { return p.first == id; }), observers_.end());
}

void aqua_gui::SelectionHolder::Notify()
{
	for (auto& [id, cb] : observers_)
		if (cb) cb();
}

HorVerLim<double> aqua_gui::SelectionHolder::GetHorVert(const ChartScaleInfo & scale_info)
{
	HorVerLim<double> hv;
	auto &vert_sel = hv.vert;
	auto &hor_sel = hv.hor;
	const auto domain = scale_info.val_info_.domain_type;
	if (domain == ChartDomainType::kTimeFrequency) {
		hv.hor = cur_sel_.time_bounds * scale_info.val_info_.min_max_bounds.hor.delta();
		hv.vert = cur_sel_.freq_bounds;
	}
	else if (domain == ChartDomainType::kWaterfall) {
		// Frequency on X (shared with the spectrum); the vertical (time) axis is
		// not a semantic selection, so show the full height.
		hv.hor = cur_sel_.freq_bounds;
		hv.vert = { scale_info.val_info_.view_bounds.vert.low,
		            scale_info.val_info_.view_bounds.vert.high };
	}
	else
	{
		hv.hor = cur_sel_.freq_bounds;
		hv.vert = cur_sel_.power_bounds;
	}
	if (vert_sel.high < vert_sel.low) std::swap(vert_sel.low, vert_sel.high);
	if (hor_sel.high < hor_sel.low) std::swap(hor_sel.low, hor_sel.high);
	return hv;
}



//======================================== SelectionDrawer ====================================


aqua_gui::SelectionDrawer::SelectionDrawer(const ChartScaleInfo & base_scale_info):
	scale_info_(base_scale_info)
{
	sel_holder_ = std::make_shared<SelectionHolder>();
	EnableDarkMode(true);
}

void aqua_gui::SelectionDrawer::SetHolder(std::shared_ptr<SelectionHolder> holder)
{
	if(holder)
		sel_holder_ = holder;
}

void aqua_gui::SelectionDrawer::EnableDarkMode(const bool is_dark)
{
	is_dark_mode_ = is_dark;
	ApplyColorScheme(is_dark ? ChartColorScheme::darkMode() : ChartColorScheme::lightMode());
}

void aqua_gui::SelectionDrawer::ApplyColorScheme(const ChartColorScheme& scheme)
{
	colors_ = scheme;
}

std::shared_ptr<SelectionHolder> aqua_gui::SelectionDrawer::GetHolder()
{
	return sel_holder_;
}

bool aqua_gui::SelectionDrawer::DrawSelections(QPainter & painter)
{
	auto &cur_chart_val = scale_info_.val_info_.view_bounds;
	auto &base_chart_val = scale_info_.val_info_.min_max_bounds;
	auto &chart_size_px = scale_info_.pix_info_.chart_size_px;
	auto domain = scale_info_.val_info_.domain_type;
	
	
	//painter
	{
		auto val_hv = sel_holder_->GetHorVert(scale_info_);
		auto &vert_sel = val_hv.vert;
		if (domain == ChartDomainType::kAnalyzeDomain) //Не отрисовываем вертикальный selection при анализе
			vert_sel.high = vert_sel.low;

		auto &hor_sel = val_hv.hor;
		HorVerLim<int> user_rect = {
			{ std::lround((hor_sel.low - cur_chart_val.hor.low) / cur_chart_val.hor.delta() * chart_size_px.hor),
			std::lround((hor_sel.high - cur_chart_val.hor.low) / cur_chart_val.hor.delta() * chart_size_px.hor) },
			std::lround((cur_chart_val.vert.high - vert_sel.high) / cur_chart_val.vert.delta() * chart_size_px.vert),
			std::lround((cur_chart_val.vert.high - vert_sel.low) / cur_chart_val.vert.delta() * chart_size_px.vert)
		};
		if (DrawRectangles(painter, user_rect)) {
			DrawMarks(painter, user_rect, val_hv);
			DrawSizes(painter, user_rect, val_hv);
		}
	}
	
	return true;
}

void aqua_gui::SelectionDrawer::EditableEvent(const QPoint& mouse_location, const mouse_event_type event_type)
{
	auto &cur_chart_val = scale_info_.val_info_.view_bounds;
	auto &chart_size_px = scale_info_.pix_info_.chart_size_px;

	const HV_Info<double> ratio_pos = {
		qBound(0, mouse_location.x(), chart_size_px.hor) / double(chart_size_px.hor),
		qBound(0, mouse_location.y(), chart_size_px.vert) / double(chart_size_px.vert)
	};
	const HV_Info<double> value_pos = {
		ratio_pos.hor * cur_chart_val.hor.delta() + cur_chart_val.hor.low,
		cur_chart_val.vert.high - ratio_pos.vert * cur_chart_val.vert.delta()
	};
	switch (event_type)
	{
	case aqua_gui::mouse_event_type::kMove:
		if (!is_pressed_) return; //Выходим при пустой отрисовке.
		
		cur_hv_.hor.high = value_pos.hor;
		cur_hv_.vert.high   = value_pos.vert;
		
		break;
	case aqua_gui::mouse_event_type::kPressedLeft:	//Начинаем
		is_pressed_ = true;
		cur_hv_.hor = { value_pos.hor,value_pos.hor };
		cur_hv_.vert	  =	{ value_pos.vert  ,value_pos.vert };
		break;
	case aqua_gui::mouse_event_type::kReleasedLeft:	//Заканчиваем
		is_pressed_ = false;
		break;
	default:
		return;
		break;
	}
	ChangeCurSelection();
}

void aqua_gui::SelectionDrawer::ChangeCurSelection()
{
	selection_info sel_info;
	const auto domain = scale_info_.val_info_.domain_type;
	if (domain == ChartDomainType::kTimeFrequency) {
		sel_info.freq_bounds = cur_hv_.vert;
		sel_info.time_bounds = cur_hv_.hor / scale_info_.val_info_.min_max_bounds.hor.delta();
		sel_info.power_bounds = {0, 1};
	}
	else if (domain == ChartDomainType::kWaterfall) {
		// Horizontal is frequency (shared with the spectrum); vertical is time.
		sel_info.freq_bounds  = cur_hv_.hor;
		sel_info.time_bounds  = cur_hv_.vert / scale_info_.val_info_.min_max_bounds.vert.delta();
		sel_info.power_bounds = {0, 1};
	}
	else
	{
		sel_info.freq_bounds  = cur_hv_.hor;
		sel_info.power_bounds = cur_hv_.vert;
		sel_info.time_bounds  = {0, 1.};
	}
	sel_holder_->UpdateSelection(sel_info);
}

bool aqua_gui::SelectionDrawer::DrawRectangles(QPainter & painter, const HorVerLim<int>& user_rect)
{

	auto &chart_size_px = scale_info_.pix_info_.chart_size_px;

	bool is_hor_valid = user_rect.hor.delta() >= 1;
	bool is_vert_valid = user_rect.vert.delta() >= 1;
	if (!is_hor_valid && !is_vert_valid) return false;

	painter.save();
	QRect limit_rect = { 0,0, chart_size_px.hor, chart_size_px.vert };
	painter.setClipRect(limit_rect);
	


	const QRect pixel_rect = { int(user_rect.hor.low), int(user_rect.vert.low),
		int(user_rect.hor.delta() + 1), int(user_rect.vert.delta() + 1) };
	{
		

		QColor fillColor(200, 255, 200, 255);
		
		QPen sel_pen;
		sel_pen.setColor(fillColor);
		sel_pen.setWidth(1);
		painter.setPen(sel_pen);

		fillColor.setAlpha(50);

		if (is_hor_valid) {
			painter.drawLine(pixel_rect.left(), 0, pixel_rect.left(), chart_size_px.vert); //Вертикальные линии
			painter.drawLine(pixel_rect.right() + 1, 0, pixel_rect.right() + 1, chart_size_px.vert);

			if (scale_info_.val_info_.domain_type != ChartDomainType::kTimeFrequency) {
				QRect fillrect(QPoint(pixel_rect.left(), 0), QPoint({ pixel_rect.right(), chart_size_px.vert }));
				painter.fillRect(fillrect, fillColor);
			}
		}


		if (is_vert_valid) {
			painter.drawLine(0, pixel_rect.top(), chart_size_px.hor, pixel_rect.top()); //Горизонтальные линии
			painter.drawLine(0, pixel_rect.bottom() + 1, chart_size_px.hor, pixel_rect.bottom() + 1);

			if (scale_info_.val_info_.domain_type == ChartDomainType::kTimeFrequency) {
				QRect fillrect(QPoint(0, pixel_rect.top()), QPoint({ chart_size_px.hor, pixel_rect.bottom() }));
				painter.fillRect(fillrect, fillColor);
			}
			
		}

	}

	//Отрисовка самого селекшена
	if (is_hor_valid && is_vert_valid)
	{
		QPen pen;
		pen.setColor(colors_.selection_border_color);
		pen.setWidth(1);
		painter.setPen(pen);
		painter.drawRect(pixel_rect);
		painter.fillRect(pixel_rect, colors_.selection_fill_color);
	}
	painter.restore();
	return true;
}
/*
user_rect - прямоугольник в пикселях.
hv_val	  - прямоугольник в значениях

*/
#define M_PI 3.14
bool aqua_gui::SelectionDrawer::DrawSizes(
	QPainter &painter,
	const HorVerLim<int>& user_rect,
	const HorVerLim<double>& hv_val)
{
	auto &chart = scale_info_.pix_info_.chart_size_px;
	const int chartW = chart.hor;
	const int chartH = chart.vert;

	painter.save();
	painter.setRenderHint(QPainter::Antialiasing, true);
	painter.setPen(QPen(colors_.text_color, 1));

	const int offset = 20;
	const int arrowSize = 8;
	const int textMargin = 5;
	const int minSizeForInsideArrows = 40;

	int left = user_rect.hor.low;
	int right = user_rect.hor.high;
	int top = user_rect.vert.low;
	int bottom = user_rect.vert.high;

	// Вспомогательная функция для отрисовки только "головы" стрелки
	auto drawArrowHead = [&](QPointF tip, double angle) {
		QPointF p1 = tip + QPointF(std::cos(angle + M_PI / 6) * arrowSize,
			std::sin(angle + M_PI / 6) * arrowSize);
		QPointF p2 = tip + QPointF(std::cos(angle - M_PI / 6) * arrowSize,
			std::sin(angle - M_PI / 6) * arrowSize);
		painter.drawPolygon(QPolygonF() << tip << p1 << p2);
	};

	/* ===============================
	ЛОГИКА ПОЗИЦИОНИРОВАНИЯ И ОТРИСОВКИ
	=============================== */
	const int textGap = 1;
	const int arrowExt = 15;
	const QColor bgColor = colors_.selection_label_bg_color;
	int y = (bottom + offset + 5 <= chartH) ? (bottom + offset) :
		(top - offset - 5 >= 0) ? (top - offset) : qBound(5, bottom + offset, chartH - 5);
	if (user_rect.vert.delta() == 0)
		y = chartH - 5;
	// Определение X (для высоты) - Приоритет СПРАВА
	int x = (right + offset + 15 <= chartW) ? (right + offset) :
		(left - offset - 15 >= 0) ? (left - offset) : qBound(5, right + offset, chartW - 5);
	if (user_rect.hor.delta() == 0) 
		x = chartW - 5;

	auto drawDimension = [&](QPointF p1, QPointF p2, bool isVertical, QString text) {
		double len = isVertical ? std::abs(p2.y() - p1.y()) : std::abs(p2.x() - p1.x());
		bool small = len < 40;

		// 1. Линия и стрелки
		painter.setPen(QPen(colors_.text_color, 1));
		painter.drawLine(p1, p2);

		if (!small) {
			if (!isVertical) { drawArrowHead(p1, 0); drawArrowHead(p2, M_PI); }
			else { drawArrowHead(p1, M_PI / 2); drawArrowHead(p2, -M_PI / 2); }
		}
		else {
			if (!isVertical) {
				painter.drawLine(p1, p1 - QPointF(arrowExt, 0));
				painter.drawLine(p2, p2 + QPointF(arrowExt, 0));
				drawArrowHead(p1, M_PI); drawArrowHead(p2, 0);
			}
			else {
				painter.drawLine(p1, p1 - QPointF(0, arrowExt));
				painter.drawLine(p2, p2 + QPointF(0, arrowExt));
				drawArrowHead(p1, -M_PI / 2); drawArrowHead(p2, M_PI / 2);
			}
		}

		// 2. Текст с фоном
		QFontMetrics fm(painter.font());
		QRectF txtRect = fm.boundingRect(text);
		txtRect.adjust(-3, 0, 3, 0);
		QPointF center = (p1 + p2) / 2.0;

		painter.save();
		if (!isVertical) {
			QRectF bgRect(center.x() - txtRect.width() / 2.0, p1.y() - txtRect.height() - textGap,
				txtRect.width(), txtRect.height());

			painter.setPen(Qt::NoPen);
			painter.setBrush(bgColor);
			painter.drawRect(bgRect);

			painter.setPen(colors_.text_color);
			painter.drawText(bgRect, Qt::AlignCenter, text);
		}
		else {
			painter.translate(p1.x() - textGap, center.y());
			painter.rotate(-90);

			QRectF bgRect(-txtRect.width() / 2.0, -txtRect.height(), txtRect.width(), txtRect.height());

			painter.setPen(Qt::NoPen);
			painter.setBrush(bgColor);
			painter.drawRect(bgRect);

			painter.setPen(colors_.text_color);
			painter.drawText(bgRect, Qt::AlignCenter, text);
		}
		painter.restore();
	};

	// Вызовы отрисовки
	if ((user_rect.hor.delta())) {
		QString hor_text = aqua_parse_tools::ValueToString(hv_val.hor.delta(), -1).c_str();
		drawDimension(QPointF(left, y), QPointF(right, y), false, hor_text);
	}
	if (user_rect.vert.delta()) {
		QString vert_text = aqua_parse_tools::ValueToString(hv_val.vert.delta(), -1).c_str();
		drawDimension(QPointF(x, top), QPointF(x, bottom), true, vert_text);
	}

	painter.restore();
	return true;
}

bool aqua_gui::SelectionDrawer::DrawMarks(QPainter & painter, const HorVerLim<int>& user_rect, const HorVerLim<double>& hv_val)
{
	auto &cur_chart_val = scale_info_.val_info_.view_bounds;
	auto &chart_size_px = scale_info_.pix_info_.chart_size_px;
	auto domain = scale_info_.val_info_.domain_type;

	using namespace aqua_parse_tools;

	// 1. Настройка стиля
	QPen dashPen(colors_.grid_line_color);
	dashPen.setDashPattern({ 7, 7 });
	painter.setPen(dashPen);

	// 2. Компактная лямбда для отрисовки плашки
	// Принимает только текст, позицию на оси и флаг ориентации
	auto drawLabel = [&](const QString& text, int p, bool isHor) {
		QFontMetrics fm = painter.fontMetrics();
		QRect tr = fm.boundingRect(text);
		int w = tr.width() + 12, h = tr.height() + 4;

		// Определяем координаты
		QRect bg = isHor ? QRect(p - w / 2, chart_size_px.vert + 5, w, h)
			: QRect(chart_size_px.hor + 5, p - h / 2, w, h);

		painter.fillRect(bg, colors_.axis_label_bg_color);
		painter.setPen(colors_.text_color);
		painter.drawText(bg, Qt::AlignCenter, text);
	};

	// 3. Главная логика обработки оси
	auto processAxis = [&](bool isHor) {
		const auto& v = isHor ? hv_val.hor : hv_val.vert;
		const auto& p = isHor ? user_rect.hor : user_rect.vert;

		if (v.delta() < 0.000001) return;

		double total_delta = isHor ? cur_chart_val.hor.delta() : cur_chart_val.vert.delta();
		int precision = GetPrecission(total_delta);

		// Рисуем центральную линию и метку, если совпадает тип домена
		bool needLine = isHor ? (domain == ChartDomainType::kFreqDomain || domain == ChartDomainType::kAnalyzeDomain)
			: (domain == ChartDomainType::kTimeFrequency);

		if (needLine) {
			int mid_p = p.low + p.delta() / 2;
			painter.setPen(dashPen);
			if (isHor) painter.drawLine(mid_p, 0, mid_p, chart_size_px.vert);
			else       painter.drawLine(0, mid_p, chart_size_px.hor, mid_p);

			drawLabel(ValueToString(v.low + v.delta() / 2, precision).c_str(), mid_p, isHor);
		}

		// Дополнительные метки по краям (> 60px)
		if (p.delta() > 60) {
			drawLabel(ValueToString(v.low, precision).c_str(), p.low, isHor);
			drawLabel(ValueToString(v.high, precision).c_str(), p.high, isHor);
		}
	};

	// 4. Вызов для обеих осей
	processAxis(true);  // Horizontal
	processAxis(false); // Vertical

	return true;
}


//============================================ MouseDrawer ====================================================
// ---- Конструктор ----
aqua_gui::MouseDrawer::MouseDrawer(ChartScaleInfo& base_scale_info)
	: scale_info_(base_scale_info)
{
	EnableDarkMode(true);
}

void aqua_gui::MouseDrawer::EnableDarkMode(const bool is_dark)
{
	is_dark_mode_ = is_dark;
	ApplyColorScheme(is_dark ? ChartColorScheme::darkMode() : ChartColorScheme::lightMode());
}

void aqua_gui::MouseDrawer::ApplyColorScheme(const ChartColorScheme& scheme)
{
	colors_ = scheme;
}

// ---- Обработка событий мыши ----
void aqua_gui::MouseDrawer::MouseEvent(const QPoint& mouse_location, mouse_event_type event_type)
{
	pos_ = mouse_location;

	switch (event_type) {
	case mouse_event_type::kPressedRight:
		if (is_inside_widget_) {
			is_panning_ = true;
			pan_start_pos_ = mouse_location;

			// Вычисляем мировые координаты в точке клика
			const auto& cur_bounds = scale_info_.val_info_.view_bounds;
			const auto& px_info = scale_info_.pix_info_;

			double t_x = double(mouse_location.x()) / px_info.chart_size_px.hor;
			double world_x = cur_bounds.hor.low + t_x * cur_bounds.hor.delta();

			double t_y = double(mouse_location.y()) / px_info.chart_size_px.vert;
			double world_y = cur_bounds.vert.high - t_y * cur_bounds.vert.delta();

			pan_world_pos_.hor = world_x;
			pan_world_pos_.vert = world_y;
		}
		break;

	case mouse_event_type::kMove:
		if (is_panning_ && is_inside_widget_) {
			PanFromMouse(scale_info_, pan_start_pos_, pan_world_pos_, mouse_location);
		}
		if (is_inside_widget_) {
			is_mouse_moving_ = true;
			mouse_move_timer_.restart();
		}
		break;

	case mouse_event_type::kReleasedRight:
		is_panning_ = false;
		break;

	default:
		break;
	}
}

// ---- Установка состояния "внутри виджета" ----
void aqua_gui::MouseDrawer::SetWidgetInsideState(bool is_enter)
{
	is_inside_widget_ = is_enter;
	if (!is_enter) {
		is_panning_ = false;   // если мышь вышла, прерываем панорамирование
	}
}

// ---- Возврат формы курсора ----
Qt::CursorShape aqua_gui::MouseDrawer::GetCursor() const
{
	if (is_panning_) {
		return Qt::ClosedHandCursor;   // зажатая рука – перетаскивание активно
	}
	if (is_inside_widget_) {
		return Qt::ArrowCursor;     // открытая рука – можно перетаскивать
	}
	return Qt::ArrowCursor;
}

// ---- Отрисовка ----
bool aqua_gui::MouseDrawer::Draw(QPainter& painter)
{
	using namespace aqua_parse_tools;
	if(mouse_move_timer_.elapsed() > mouse_move_hysteresis_msec_)
		is_mouse_moving_ = false;
	if (!is_inside_widget_)
		return true;

	auto &cur_chart_val = scale_info_.val_info_.view_bounds;
	auto &chart_size_px = scale_info_.pix_info_.chart_size_px;
	auto hor_px = pos_.x();
	auto vert_px = pos_.y();

	if (hor_px < 0 || hor_px > chart_size_px.hor) return true;
	if (vert_px < 0 || vert_px > chart_size_px.vert) return true;

	auto val_hor = cur_chart_val.hor.low + double(hor_px) / chart_size_px.hor * cur_chart_val.hor.delta();
	auto val_vert = cur_chart_val.vert.low + (1.0 - double(vert_px) / chart_size_px.vert) * cur_chart_val.vert.delta();

	QPen dashPen(colors_.grid_line_color);
	dashPen.setDashPattern({ 7, 7 });
	painter.setPen(dashPen);

	painter.drawLine(hor_px, 0, hor_px, chart_size_px.vert);
	painter.drawLine(0, vert_px, chart_size_px.hor, vert_px);

	auto drawValueLabel = [&](const QString& text, int ref_x, int ref_y, bool isBottomAxis, bool draw_inside) {
		QFontMetrics fm = painter.fontMetrics();
		int padding_h = 6;
		int padding_v = 2;
		int margin_offset = 5;

		QRect text_rect = fm.boundingRect(text);
		int w = text_rect.width() + padding_h * 2;
		int h = text_rect.height() + padding_v * 2;

		int final_x = 0, final_y = 0;

		if (isBottomAxis) {
			final_x = ref_x - w / 2;
			if (draw_inside) {
				final_y = ref_y - h;
			}
			else {
				final_y = ref_y + margin_offset;
			}
		}
		else {
			final_y = ref_y - h / 2;
			if (draw_inside) {
				final_x = ref_x - w;
			}
			else {
				final_x = ref_x + margin_offset;
			}
			if (w != scale_info_.pix_info_.margin_px.hor && scale_info_.pix_info_.margin_px.hor != 0) {
				scale_info_.pix_info_.margin_px.hor = std::max(scale_info_.pix_info_.margin_px.hor, w);
				scale_info_.pix_info_.chart_size_px = scale_info_.pix_info_.widget_size_px - scale_info_.pix_info_.margin_px;
			}
		}

		QRect bgRect(final_x, final_y, w, h);
		painter.fillRect(bgRect, colors_.mouse_label_bg_color);
		painter.setPen(colors_.text_color);
		painter.drawText(bgRect, Qt::AlignCenter, text);
	};

	QString vert_text = ValueToString(val_vert, GetPrecission(cur_chart_val.vert.delta())).c_str();
	bool vert_inside = (scale_info_.pix_info_.margin_px.hor <= 0);
	drawValueLabel(vert_text, chart_size_px.hor, vert_px, false, vert_inside);

	QString hor_text = ValueToString(val_hor, GetPrecission(cur_chart_val.hor.delta())).c_str();
	bool hor_inside = (scale_info_.pix_info_.margin_px.vert <= 0);
	drawValueLabel(hor_text, hor_px, chart_size_px.vert, true, hor_inside);
	return true;
}
