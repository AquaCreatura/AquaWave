#include "Utilities/aqua_log.h"
#include "AxisPainter.h"

#include "Utilities/parse_tools.h"

#include <qdebug.h>
#include <qfontmetrics.h>

#include <algorithm>

using namespace aqua_gui;
constexpr int hatch_size_px_c_expr  =  10;

namespace
{
struct AxisGridJob
{
    int widget_w{ 0 };
    int widget_h{ 0 };
    int chart_w{ 0 };
    int chart_h{ 0 };
    QColor grad_start;
    QColor grad_end;
    QColor grid_color;
    QColor frame_color;
    std::vector<int> hor_px;
    std::vector<int> vert_px;
};

void RenderAxisGridImage(const AxisGridJob& job, QImage& image)
{
    image = QImage(job.widget_w, job.widget_h, QImage::Format_ARGB32_Premultiplied);
    if (image.isNull())
        return;
    image.fill(Qt::transparent);

    QPainter p(&image);
    QLinearGradient strange_grad(0, 0, job.widget_w, job.widget_h);
    strange_grad.setColorAt(0, job.grad_start);
    strange_grad.setColorAt(1, job.grad_end);
    QPainterPath polyg;
    polyg.moveTo(0, job.widget_h);
    polyg.lineTo(0, job.chart_h);
    polyg.lineTo(job.chart_w, job.chart_h);
    polyg.lineTo(job.chart_w, 0);
    polyg.lineTo(job.widget_w, 0);
    polyg.lineTo(job.widget_w, job.widget_h);
    polyg.lineTo(0, job.widget_h);
    p.fillPath(polyg, strange_grad);

    for (int x : job.hor_px)
        p.fillRect(QRect(x, 0, 1, job.chart_h), job.grid_color);
    for (int px : job.vert_px)
    {
        const int y = job.chart_h - px;
        p.fillRect(QRect(0, y, job.chart_w, 1), job.grid_color);
    }
    p.fillRect(QRect(0, job.chart_h - 1, job.chart_w + 2, 3), job.frame_color);
    p.fillRect(QRect(job.chart_w - 1, 0, 3, job.chart_h + 2), job.frame_color);
}
} // namespace

AxisManager::AxisManager(const ChartScaleInfo & base_scale_info):
scale_info_(base_scale_info)
{
	EnableDarkMode(true);
}

AxisManager::~AxisManager()
{
	Shutdown();
}

void AxisManager::Shutdown()
{
	if (grid_worker_.joinable())
		grid_worker_.join();
}

void AxisManager::EnableDarkMode(const bool is_dark)
{
	is_dark_mode_ = is_dark;
	colors_ = is_dark ? AxisColorScheme::darkMode() : AxisColorScheme::lightMode();
	need_be_updated_ = true;
	grid_stale_ = true;
}

void AxisManager::InitHorizontal(const QString & ox_name)
{
    //need be updated, only if there is a new unique text
    if(!ox_name.isEmpty() && (ox_name != axis_.hor.qstr_suffix)) 
    {
        axis_.hor.qstr_suffix = ox_name;
        need_be_updated_             = true;
    }
}

void AxisManager::InitVertical(const QString & oy_name)
{
    //need be updated, only if there is a new unique text
    if(!oy_name.isEmpty() && (oy_name != axis_.vert.qstr_suffix)) 
    {
        axis_.vert.qstr_suffix   = oy_name;
        need_be_updated_             = true;
    }
}

// Базовый слой осей (градиент маржинов + сетка + рамка) собирается в фоновом
// потоке по снимку геометрии/цветов/позиций линий; GUI его только блитит.
void AxisManager::StartGridRender()
{
    if (grid_rendering_.load())
        return;
    if (grid_worker_.joinable())
        grid_worker_.join();

    const auto& pix = scale_info_.pix_info_;
    AxisGridJob job;
    job.widget_w = pix.widget_size_px.hor;
    job.widget_h = pix.widget_size_px.vert;
    job.chart_w  = pix.chart_size_px.hor;
    job.chart_h  = pix.chart_size_px.vert;
    job.grad_start = colors_.margin_gradient_start;
    job.grad_end   = colors_.margin_gradient_end;
    job.grid_color = colors_.grid_color;
    job.frame_color = colors_.frame_color;
    job.hor_px.reserve(axis_.hor.grid_info.grid_lines_.size());
    for (const auto& line : axis_.hor.grid_info.grid_lines_)
        job.hor_px.push_back(line.pixel_number_);
    job.vert_px.reserve(axis_.vert.grid_info.grid_lines_.size());
    for (const auto& line : axis_.vert.grid_info.grid_lines_)
        job.vert_px.push_back(line.pixel_number_);

    grid_stale_ = false;
    grid_rendering_ = true;
    grid_worker_ = std::thread([this, job]() {
        QImage image;
        RenderAxisGridImage(job, image);
        {
            std::lock_guard<std::mutex> lock(grid_mutex_);
            grid_image_ = std::move(image);
        }
        grid_rendering_ = false;
    });
}

bool AxisManager::DrawAxis(QPainter& passed_painter)
{
    const auto& pix = scale_info_.pix_info_;
    const int widget_w = pix.widget_size_px.hor;
    const int widget_h = pix.widget_size_px.vert;
    const int chart_w  = pix.chart_size_px.hor;
    const int chart_h  = pix.chart_size_px.vert;
    if (widget_w <= 0 || widget_h <= 0 || chart_w <= 0 || chart_h <= 0)
        return false;
    // SPG рисует подписи вертикальной оси у правого края графика (левее маржина),
    // поэтому правая полоса захватывает небольшой участок внутри области графика.
    const int vert_origin_x = std::max(0, chart_w - 80);
    const int vert_strip_w  = widget_w - vert_origin_x;

    if (last_widget_size_ != pix.widget_size_px || last_chart_size_ != pix.chart_size_px)
    {
        last_widget_size_ = pix.widget_size_px;
        last_chart_size_  = pix.chart_size_px;
        need_be_updated_  = true;
        grid_stale_       = true;
    }

    QPen text_pen;
    text_pen.setColor(colors_.text_color);
    QPen frame_pen;
    frame_pen.setColor(colors_.frame_color);
    frame_pen.setWidth(3);

    if (ShouldRedraw())
    {
        user_action_mode_ = true;
        user_action_timer_.restart();

        axis_.hor.grid_info.FillLineVectors(chart_w, scale_info_.val_info_.view_bounds.hor);
        axis_.vert.grid_info.FillLineVectors(chart_h, scale_info_.val_info_.view_bounds.vert);

        if (hor_strip_.size() != QSize(std::max(1, widget_w), std::max(1, widget_h - chart_h)))
            hor_strip_ = QPixmap(std::max(1, widget_w), std::max(1, widget_h - chart_h));
        if (vert_strip_.size() != QSize(std::max(1, vert_strip_w), std::max(1, chart_h)))
            vert_strip_ = QPixmap(std::max(1, vert_strip_w), std::max(1, chart_h));
        hor_strip_.fill(Qt::transparent);
        vert_strip_.fill(Qt::transparent);

        // Нижняя полоса: только засечки и числа.
        {
            QPainter cur_painter(&hor_strip_);
            cur_painter.translate(0, -chart_h);

            const int dot_power_string = axis_.hor.grid_info.GetFloatStringPower();
            cur_painter.setPen(text_pen);
            cur_painter.drawText(5, widget_h - 5, axis_.hor.qstr_suffix);

            for (const auto& hor_line : axis_.hor.grid_info.grid_lines_)
            {
                const QPoint axis_point = {hor_line.pixel_number_, chart_h};
                cur_painter.setPen(frame_pen);
                cur_painter.drawLine(axis_point, QPoint(hor_line.pixel_number_, chart_h + hatch_size_px_c_expr));
                if (hor_line.is_text_line_)
                {
                    cur_painter.setPen(text_pen);
                    auto casted_string = aqua_parse_tools::ValueToString(hor_line.value_, dot_power_string);
                    QString str_value(casted_string.c_str());
                    cur_painter.drawText(QPoint(axis_point.x() - 10, axis_point.y() + 20), str_value);
                }
            }
        }

        // Правая полоса: только засечки и числа.
        {
            QPainter cur_painter(&vert_strip_);
            cur_painter.translate(-vert_origin_x, 0);

            const int dot_power_string = axis_.vert.grid_info.GetFloatStringPower();
            const auto domain = scale_info_.val_info_.domain_type;
            const bool is_spg = (domain == ChartDomainType::kTimeFrequency);
            const bool is_waterfall = (domain == ChartDomainType::kWaterfall);
            const bool hide_right_axis = is_spg || is_waterfall;

            if (!hide_right_axis)
            {
                cur_painter.setPen(text_pen);
                cur_painter.drawText(chart_w + 5, 15, axis_.vert.qstr_suffix);
            }
            for (const auto& vert_line : axis_.vert.grid_info.grid_lines_)
            {
                const QPoint axis_point = {chart_w, chart_h - vert_line.pixel_number_};
                if (!hide_right_axis)
                {
                    cur_painter.setPen(frame_pen);
                    cur_painter.drawLine(axis_point, QPoint(chart_w + hatch_size_px_c_expr, axis_point.y()));
                }
                if (vert_line.is_text_line_ && !is_waterfall)
                {
                    auto casted_string = aqua_parse_tools::ValueToString(vert_line.value_, dot_power_string);
                    QString str_value(casted_string.c_str());
                    if (is_spg)
                    {
                        const QFontMetrics fm(cur_painter.font());
                        const QRect text_rect = fm.boundingRect(str_value);
                        const int w = text_rect.width() + 6;
                        const int h = text_rect.height() + 4;
                        const int y = std::clamp(axis_point.y() - h / 2, 0, std::max(0, chart_h - h));
                        const QRect bg_rect(std::max(0, chart_w - w - 4), y, w, h);
                        QColor bg_color = colors_.margin_gradient_end;
                        bg_color.setAlpha(180);
                        cur_painter.fillRect(bg_rect, bg_color);
                        cur_painter.setPen(text_pen);
                        cur_painter.drawText(bg_rect, Qt::AlignCenter, str_value);
                    }
                    else
                    {
                        cur_painter.setPen(text_pen);
                        cur_painter.drawText(QPoint(axis_point.x() + 5, axis_point.y() - 5), str_value);
                    }
                }
            }
        }

        need_be_updated_        = false;
        last_val_scaled_bounds_ = scale_info_.val_info_.view_bounds;
        grid_stale_ = true;
    }
    else if (user_action_timer_.elapsed() > 100)
    {
        user_action_mode_ = false;
    }

    if (grid_stale_)
        StartGridRender();

    QImage grid;
    {
        std::lock_guard<std::mutex> lock(grid_mutex_);
        grid = grid_image_;
    }
    if (!grid.isNull())
        passed_painter.drawImage(0, 0, grid);

    if (chart_h < widget_h)
        passed_painter.drawPixmap(0, chart_h, hor_strip_);
    if (chart_w < widget_w)
        passed_painter.drawPixmap(vert_origin_x, 0, vert_strip_);
    return true;
}

bool aqua_gui::AxisManager::ShouldRedraw() const
{
    return need_be_updated_ || last_widget_size_!=scale_info_.pix_info_.widget_size_px || last_chart_size_ != scale_info_.pix_info_.chart_size_px
                || last_val_scaled_bounds_ != scale_info_.val_info_.view_bounds;
}

template<typename W>
bool IsInBound(const W left_val, const W passed_val, const W right_val)
{
    return (passed_val > left_val) && (passed_val < right_val);
}
bool AxisManager::LinesInfo::FillLineVectors(const int distance_px_, const Limits<double>& val_bounds)
{
	grid_lines_.clear();

	const bool is_inverted = val_bounds.high < val_bounds.low;
	const double low = is_inverted ? val_bounds.high : val_bounds.low;
	const double high = is_inverted ? val_bounds.low : val_bounds.high;
	const double delta_val = high - low;
    if (delta_val <= 0.0 || distance_px_ <= 0 || !std::isfinite(delta_val) || delta_val < 1.e-20) {
        AQUA_LOG_WARN(gui) << "FillLineVectors error passed values\n";
        return false;
    }
		

											// Максимально допустимое количество линий, исходя из пиксельного шага
	const int max_lines_count = distance_px_ / range_between_lines_px_ + 1;

	// Желаемое количество линий (обычно 5-10, но не больше max_lines_count)
	const int desired_lines_count = std::min(10, max_lines_count);
	const double rough_step = delta_val / desired_lines_count;

	// Функция подбирает "красивый" шаг, кратный 1,2,5 * 10^n
	auto nice_step = [](double x) -> double {
		if (x <= 0.0) return 1.0;
		double exponent = floor(log10(x));
		double mantissa = x / pow(10, exponent);
		// выбираем ближайшее из набора {1, 2, 5}
		if (mantissa < 1.5)      mantissa = 1.0;
		else if (mantissa < 3.0) mantissa = 2.0;
		else if (mantissa < 7.0) mantissa = 5.0;
		else                     mantissa = 10.0;
		return mantissa * pow(10, exponent);
	};

	double step = nice_step(rough_step);

	// Убедимся, что при этом шаге количество линий не превышает максимум
	int lines_count = static_cast<int>(delta_val / step) + 1;
	if (lines_count > max_lines_count) {
		// Если линий слишком много, увеличиваем шаг до следующего "красивого"
		step = nice_step(step * 1.1);   // небольшое смещение, чтобы гарантированно перейти на следующий уровень
		lines_count = static_cast<int>(delta_val / step) + 1;
	}

	const int lines_per_text = (lines_count >= 5) ? 2 : 1;
	const double text_step = step * lines_per_text;

	grid_lines_delta_ = text_step;   // сохраняем для внешнего использования

	const double x_scale = distance_px_ / delta_val;
	const int right_text_limit = (distance_px_ > empty_margin_.second)
		? distance_px_ - empty_margin_.second
		: 0;

	// Находим первую линию, не меньшую low и кратную step
	double first_line = low;
	double remainder = fmod(low, step);
	if (std::abs(remainder) > 1e-12) {               // учитываем погрешность
		if (remainder < 0)
			first_line = low - remainder;            // для отрицательных: low - (-rem) = low + |rem|
		else
			first_line = low + (step - remainder);
	}

	// Проходим по всем линиям от first_line до high включительно
	for (double value = first_line; value <= high + 1e-12; value += step) {
		// Контроль выхода за границы из-за погрешностей
		if (value < low - 1e-12 || value > high + 1e-12)
			continue;

		int pixel = static_cast<int>((value - low) * x_scale);
		if (!IsInBound(5, pixel, distance_px_ - 5))
			continue;   // слишком близко к краям

		LineInfo info;
		info.pixel_number_ = pixel;

		// Линия считается текстовой, если она близка к целому кратному text_step
		double rem = fmod(value, text_step);
		// Приводим остаток к положительному значению в [0, text_step)
		if (rem < 0) rem += text_step;
		double dist_to_multiple = std::min(rem, text_step - rem);
		if (dist_to_multiple < text_step * 0.1) {   // допуск 10% от шага
													// Дополнительно проверяем, попадает ли подпись в область без отступов
			if (IsInBound(empty_margin_.first, pixel, right_text_limit)) {
				info.is_text_line_ = true;
				info.value_ = value;                 // сохраняем значение для подписи
			}
		}

		grid_lines_.push_back(info);
	}

	return true;
}
int AxisManager::LinesInfo::GetFloatStringPower()
{
    return std::max(0., -1 * log10(grid_lines_delta_) + 1);
}
