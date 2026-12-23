#include "ChartMinimap.h"

#include "GUI/Charts/ChartInterface.h"
#include "GUI/Tools/Chart tiler/ChartTiler.h"
#include "Utilities/ThemeManager.h"

#include <QEvent>
#include <QHelpEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QToolTip>

#include <algorithm>
#include <cmath>

namespace
{
	constexpr int kEdgePad = 8;          // отступ от края области графика
	constexpr int kMapWidth = 180;       // максимальная ширина карты
	constexpr int kMapMinWidth = 96;     // на маленьком графике карта пропорционально меньше
	constexpr int kMapMinHeight = 32;
	constexpr int kMapMaxHeight = 120;
	constexpr int kBtnSize = 18;         // кнопка сворачивания слева от карты
	constexpr int kBtnGap = 4;
	constexpr int kRefreshMs = 1000;     // картинка обновляется раз в секунду

	// Сдвинуть окно вида (размер не меняется) к центру center в пределах world.
	Limits<double> ShiftCenter(const Limits<double>& view, double center, const Limits<double>& world)
	{
		const double delta = view.delta();
		double low = center - delta / 2.;
		if (low < world.low) low = world.low;
		if (low + delta > world.high) low = world.high - delta;
		if (low < world.low) low = world.low; // вид шире карты - прижимаем к краю
		return { low, low + delta };
	}

	// Отрезок вида [lo, hi] в пикселях карты: прижимаем к карте, держим
	// минимальную заметную длину; если вид целиком за пределами карты -
	// ставим метку у ближайшего края, чтобы не терять его.
	void FitViewInterval(double lo, double hi, double map_lo, double map_hi, double min_side,
		double& out_lo, double& out_hi)
	{
		if (hi <= map_lo)
		{
			out_lo = map_lo;
			out_hi = map_lo + min_side;
			return;
		}
		if (lo >= map_hi)
		{
			out_hi = map_hi;
			out_lo = map_hi - min_side;
			return;
		}
		out_lo = std::max(lo, map_lo);
		out_hi = std::min(hi, map_hi);
		if (out_hi - out_lo < min_side)
		{
			const double mid = std::clamp((out_lo + out_hi) / 2., map_lo + min_side / 2., map_hi - min_side / 2.);
			out_lo = mid - min_side / 2.;
			out_hi = mid + min_side / 2.;
		}
	}
}

ChartMinimap::ChartMinimap(ChartInterface* chart, ChartTiler& tiler, ChartScaleInfo& scale_info)
	: QWidget(chart), chart_(chart), tiler_(tiler), scale_info_(scale_info)
{
	setAttribute(Qt::WA_NoSystemBackground, true);
	setAttribute(Qt::WA_TranslucentBackground, true);
	// Глобальный QSS темы красит QWidget фоном - для оверлея он должен быть прозрачным
	setStyleSheet(QStringLiteral("background: transparent; border: none;"));
	setMouseTracking(true);
	setFocusPolicy(Qt::NoFocus);
	timer_.setInterval(kRefreshMs);
	connect(&timer_, &QTimer::timeout, this, &ChartMinimap::OnTimer);
	deferred_timer_.setSingleShot(true);
	deferred_timer_.setInterval(120);
	connect(&deferred_timer_, &QTimer::timeout, this, &ChartMinimap::OnTimer);
	if (chart_)
	{
		chart_->installEventFilter(this);
		// Состояние масштаба/вида меняется в самом графике - карта сама следит за ним.
		const bool dark = aqua::ThemeManager::instance().isDark();
		EnableDarkMode(dark);
		aqua::ThemeManager::instance().addListener(this, [this](aqua::Theme t) {
			EnableDarkMode(t == aqua::Theme::Dark);
		});
	}
	else
		EnableDarkMode(true);
	Relayout();
}

void ChartMinimap::EnableDarkMode(bool is_dark)
{
	// Фон карты всегда тёмный: палитра данных (белые пики) должна читаться
	// в обеих темах, как на мини-картинке прибора.
	panel_bg_ = QColor(14, 15, 20, 225);
	view_outline_ = QColor(0, 0, 0, 220);
	if (is_dark)
	{
		panel_border_  = QColor(160, 160, 160, 170);
		button_bg_     = QColor(32, 32, 36, 220);
		button_border_ = QColor(170, 170, 170, 190);
		glyph_color_   = QColor(235, 235, 235, 240);
		view_border_   = QColor(255, 255, 255, 235);
		view_fill_     = QColor(255, 255, 255, 45);
	}
	else
	{
		panel_border_  = QColor(90, 110, 130, 180);
		button_bg_     = QColor(255, 255, 255, 230);
		button_border_ = QColor(70, 95, 120, 200);
		glyph_color_   = QColor(30, 45, 60, 240);
		view_border_   = QColor(255, 159, 67, 255);
		view_fill_     = QColor(255, 159, 67, 70);
	}
	update();
}

void ChartMinimap::Relayout()
{
	const auto& px = scale_info_.pix_info_.chart_size_px;
	map_w_ = kMapWidth;
	map_h_ = 80;
	if (px.hor > 0 && px.vert > 0)
	{
		map_w_ = std::clamp(int(std::lround(px.hor * 0.20)), kMapMinWidth, kMapWidth);
		map_h_ = std::clamp(int(std::lround(double(map_w_) * px.vert / px.hor)), kMapMinHeight, kMapMaxHeight);
	}
	const int w = expanded_ ? kBtnSize + kBtnGap + map_w_ : kBtnSize;
	const int h = expanded_ ? map_h_ : kBtnSize;
	const bool size_changed = (w != width() || h != height());
	if (size_changed)
		setFixedSize(w, h);
	move(std::max(0, px.hor - w - kEdgePad), kEdgePad);
	raise();
	if (expanded_ && isVisible() && size_changed)
	{
		// старую картинку растягиваем до нового размера; пересчёт - без спешки,
		// чтобы не тормозить перетаскивание рамки окна
		deferred_timer_.start();
	}
	update();
}

void ChartMinimap::RefreshImage()
{
	if (!expanded_ || !isVisible() || !chart_)
		return;
	const HorVerLim<double> world = MapWorldBounds();
	if (!(world.hor.delta() > 0.) || !(world.vert.delta() > 0.) || map_w_ <= 0 || map_h_ <= 0)
		return;
	deferred_timer_.stop();
	const QImage fresh = tiler_.RenderOverview(world, { map_w_, map_h_ });
	if (fresh.isNull())
	{
		// Актуальных данных в базовом тайле пока нет (например, после смены FFT
		// в зумленном тайле) - старую карту не сбрасываем, ждём данных.
		failed_world_ = world;
		return;
	}
	failed_world_ = HorVerLim<double>{ { 0., 0. }, { 0., 0. } };
	map_image_ = fresh;
	rendered_world_ = world;
	update();
}

// Картинка пересобирается только когда сменился масштаб карты (ENTER/Back/границы),
// но не на каждый ресайз - его закрывает отложенный таймер.
void ChartMinimap::EnsureImage()
{
	if (!expanded_)
		return;
	const HorVerLim<double> world = MapWorldBounds();
	if (!(world.hor.delta() > 0.) || !(world.vert.delta() > 0.))
		return;
	if (map_image_.isNull() || !(rendered_world_ == world))
	{
		if (isVisible() && !(failed_world_ == world))
			RefreshImage();
		else
			update();
	}
}

void ChartMinimap::OnTimer()
{
	RefreshImage();
}

void ChartMinimap::ToggleExpanded()
{
	expanded_ = !expanded_;
	if (expanded_)
		timer_.start();
	else
	{
		timer_.stop();
		deferred_timer_.stop();
	}
	Relayout();
}

QRectF ChartMinimap::ButtonRect() const
{
	return QRectF(0, 0, kBtnSize, kBtnSize);
}

QRectF ChartMinimap::MapRect() const
{
	return expanded_ ? QRectF(kBtnSize + kBtnGap, 0, map_w_, map_h_) : QRectF();
}

HorVerLim<double> ChartMinimap::MapWorldBounds() const
{
	const auto& val = scale_info_.val_info_;
	HorVerLim<double> bounds = val.map_bounds;
	const auto& base = val.min_max_bounds;
	if (!(bounds.hor.delta() > 0.) || !(bounds.vert.delta() > 0.))
		return base;
	// У DPX/анализа вертикаль - адаптивная шкала мощности: берём её из base.
	if (val.domain_type != ChartDomainType::kTimeFrequency)
		bounds.vert = base.vert;
	bounds.hor.low  = std::max(bounds.hor.low,  base.hor.low);
	bounds.hor.high = std::min(bounds.hor.high, base.hor.high);
	bounds.vert.low = std::max(bounds.vert.low, base.vert.low);
	bounds.vert.high= std::min(bounds.vert.high, base.vert.high);
	if (!(bounds.hor.delta() > 0.) || !(bounds.vert.delta() > 0.))
		return base;
	return bounds;
}

QPointF ChartMinimap::MapPointToWorld(const QPoint& pos) const
{
	const QRectF rect = MapRect();
	const HorVerLim<double> world = MapWorldBounds();
	const double x = std::clamp(double(pos.x()) - rect.left(), 0., rect.width());
	const double y = std::clamp(double(pos.y()) - rect.top(), 0., rect.height());
	return QPointF(world.hor.low + x / rect.width() * world.hor.delta(),
		world.vert.high - y / rect.height() * world.vert.delta());
}

void ChartMinimap::DragTo(const QPoint& pos)
{
	if (!chart_)
		return;
	const QRectF rect = MapRect();
	const HorVerLim<double> world = MapWorldBounds();
	if (rect.width() <= 0. || rect.height() <= 0. ||
		!(world.hor.delta() > 0.) || !(world.vert.delta() > 0.))
		return;
	const QPointF point = MapPointToWorld(pos);
	const HorVerLim<double> cur = scale_info_.val_info_.view_bounds;
	const auto& base = scale_info_.val_info_.min_max_bounds;
	// Если вид шире карты (мягкий зум у файла), границы - полные границы графика
	const Limits<double> hor_limits  = (cur.hor.delta()  <= world.hor.delta())  ? world.hor  : base.hor;
	const Limits<double> vert_limits = (cur.vert.delta() <= world.vert.delta()) ? world.vert : base.vert;
	HorVerLim<double> next = cur;
	next.hor  = ShiftCenter(cur.hor,  point.x() + drag_offset_x_, hor_limits);
	next.vert = ShiftCenter(cur.vert, point.y() + drag_offset_y_, vert_limits);
	if (next.hor == cur.hor && next.vert == cur.vert)
		return;
	const Limits<double> freq_before = chart_->GetFreqViewBoundsMhz();
	scale_info_.val_info_.view_bounds = next;
	const Limits<double> freq_after = chart_->GetFreqViewBoundsMhz();
	if (freq_after != freq_before)
		emit chart_->FreqViewChanged(freq_after);
	chart_->update();
	update();
}

void ChartMinimap::UpdateCursor(const QPoint& pos)
{
	if (dragging_)
		setCursor(Qt::ClosedHandCursor);
	else if (ButtonRect().contains(pos))
		setCursor(Qt::PointingHandCursor);
	else if (expanded_ && MapRect().contains(pos))
		setCursor(Qt::OpenHandCursor);
	else
		setCursor(Qt::ArrowCursor);
}

void ChartMinimap::mousePressEvent(QMouseEvent* event)
{
	if (event->button() != Qt::LeftButton)
	{
		QWidget::mousePressEvent(event);
		return;
	}
	if (ButtonRect().contains(event->pos()))
	{
		ToggleExpanded();
		return;
	}
	if (expanded_ && MapRect().contains(event->pos()) && chart_)
	{
		chart_->setFocus();
		const HorVerLim<double> view = scale_info_.val_info_.view_bounds;
		const QPointF point = MapPointToWorld(event->pos());
		const bool inside_view = view.hor.has_inside(point.x()) && view.vert.has_inside(point.y());
		drag_offset_x_ = inside_view ? view.hor.mid() - point.x() : 0.;
		drag_offset_y_ = inside_view ? view.vert.mid() - point.y() : 0.;
		dragging_ = true;
		setCursor(Qt::ClosedHandCursor);
		DragTo(event->pos());
		return;
	}
	QWidget::mousePressEvent(event);
}

void ChartMinimap::mouseMoveEvent(QMouseEvent* event)
{
	if (dragging_)
	{
		DragTo(event->pos());
		return;
	}
	UpdateCursor(event->pos());
	QWidget::mouseMoveEvent(event);
}

void ChartMinimap::mouseReleaseEvent(QMouseEvent* event)
{
	if (event->button() == Qt::LeftButton && dragging_)
	{
		DragTo(event->pos());
		dragging_ = false;
	}
	UpdateCursor(event->pos());
	QWidget::mouseReleaseEvent(event);
}

bool ChartMinimap::eventFilter(QObject* watched, QEvent* event)
{
	if (watched == chart_)
	{
		if (event->type() == QEvent::Resize)
		{
			if (!relayout_queued_)
			{
				relayout_queued_ = true;
				QTimer::singleShot(0, this, &ChartMinimap::DeferredRelayout);
			}
		}
		else if (event->type() == QEvent::Paint)
		{
			EnsureImage();
			update();
		}
	}
	return QWidget::eventFilter(watched, event);
}

void ChartMinimap::DeferredRelayout()
{
	relayout_queued_ = false;
	Relayout();
}

bool ChartMinimap::event(QEvent* event)
{
	if (event && event->type() == QEvent::ToolTip)
	{
		auto* help = static_cast<QHelpEvent*>(event);
		if (ButtonRect().contains(help->pos()))
		{
			QToolTip::showText(help->globalPos(), expanded_ ? QStringLiteral("collapse mini-map") : QStringLiteral("expand mini-map"), this, ButtonRect().toRect());
			return true;
		}
		QToolTip::hideText();
	}
	return QWidget::event(event);
}

void ChartMinimap::showEvent(QShowEvent* event)
{
	QWidget::showEvent(event);
	if (expanded_)
	{
		timer_.start();
		deferred_timer_.stop();
		Relayout();
		RefreshImage();
	}
}

void ChartMinimap::hideEvent(QHideEvent* event)
{
	timer_.stop();
	deferred_timer_.stop();
	QWidget::hideEvent(event);
}

void ChartMinimap::DrawButton(QPainter& painter) const
{
	const QRectF rect = ButtonRect().adjusted(0.5, 0.5, -0.5, -0.5);
	painter.save();
	painter.setPen(QPen(button_border_, 1.));
	painter.setBrush(button_bg_);
	painter.drawRoundedRect(rect, 4., 4.);

	// Шеврон: вправо (свернуть) / влево (развернуть)
	const QPointF center = rect.center();
	const double dx = expanded_ ? 1.5 : -1.5;
	QPainterPath path;
	path.moveTo(center.x() - dx, center.y() - 3.5);
	path.lineTo(center.x() + dx, center.y());
	path.lineTo(center.x() - dx, center.y() + 3.5);
	QPen glyph_pen(glyph_color_, 1.6);
	glyph_pen.setCapStyle(Qt::RoundCap);
	glyph_pen.setJoinStyle(Qt::RoundJoin);
	painter.setPen(glyph_pen);
	painter.setBrush(Qt::NoBrush);
	painter.drawPath(path);
	painter.restore();
}

void ChartMinimap::DrawMap(QPainter& painter) const
{
	const QRectF rect = MapRect();
	if (rect.width() <= 0. || rect.height() <= 0.)
		return;

	QPainterPath clip;
	clip.addRoundedRect(rect, 5., 5.);
	painter.save();
	painter.setClipPath(clip);
	painter.fillRect(rect, panel_bg_);
	if (!map_image_.isNull())
		painter.drawImage(rect, map_image_);

	if (chart_)
	{
		const HorVerLim<double> world = MapWorldBounds();
		const auto& view = scale_info_.val_info_.view_bounds;
		if (world.hor.delta() > 0. && world.vert.delta() > 0. &&
			std::isfinite(world.hor.delta()) && std::isfinite(world.vert.delta()))
		{
			const double x0 = rect.left() + (view.hor.low  - world.hor.low) / world.hor.delta() * rect.width();
			const double x1 = rect.left() + (view.hor.high - world.hor.low) / world.hor.delta() * rect.width();
			const double y0 = rect.top()  + (world.vert.high - view.vert.high) / world.vert.delta() * rect.height();
			const double y1 = rect.top()  + (world.vert.high - view.vert.low)  / world.vert.delta() * rect.height();
			// Рамка вида не сливается с рамкой карты: держим её на 1 px внутри.
			double left = 0., right = 0., top = 0., bottom = 0.;
			FitViewInterval(x0, x1, rect.left() + 1., rect.right() - 1., 5., left, right);
			FitViewInterval(y0, y1, rect.top() + 1., rect.bottom() - 1., 5., top, bottom);
			const QRectF view_rect(left, top, right - left, bottom - top);
			painter.fillRect(view_rect, view_fill_);
			painter.setBrush(Qt::NoBrush);
			// тёмный контур + светлая/цветная рамка: видна и на белых пиках, и на тёмном фоне
			painter.setPen(QPen(view_outline_, 2.6));
			painter.drawRect(view_rect);
			painter.setPen(QPen(view_border_, 1.2));
			painter.drawRect(view_rect);
		}
	}
	painter.restore();

	painter.save();
	painter.setPen(QPen(panel_border_, 1.));
	painter.setBrush(Qt::NoBrush);
	painter.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), 5., 5.);
	painter.restore();
}

void ChartMinimap::paintEvent(QPaintEvent* /*event*/)
{
	if (expanded_)
		EnsureImage();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing, true);
	if (expanded_)
		DrawMap(painter);
	DrawButton(painter);
}
