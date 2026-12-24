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
	constexpr int kResizeDebounceMs = 120;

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

	// Прямоугольник текущего вида в пикселях карты. Рамка вида не сливается с
	// рамкой карты: держим её на 1 px внутри.
	QRectF ViewRectInMap(const QRectF& map_rect, const HorVerLim<double>& world, const HorVerLim<double>& view)
	{
		const double x0 = map_rect.left() + (view.hor.low  - world.hor.low) / world.hor.delta() * map_rect.width();
		const double x1 = map_rect.left() + (view.hor.high - world.hor.low) / world.hor.delta() * map_rect.width();
		const double y0 = map_rect.top()  + (world.vert.high - view.vert.high) / world.vert.delta() * map_rect.height();
		const double y1 = map_rect.top()  + (world.vert.high - view.vert.low)  / world.vert.delta() * map_rect.height();
		double left = 0., right = 0., top = 0., bottom = 0.;
		FitViewInterval(x0, x1, map_rect.left() + 1., map_rect.right() - 1., 5., left, right);
		FitViewInterval(y0, y1, map_rect.top() + 1., map_rect.bottom() - 1., 5., top, bottom);
		return QRectF(left, top, right - left, bottom - top);
	}
}

// =====================================================================
// Жизненный цикл, настройка, раскладка
// =====================================================================

ChartMinimap::ChartMinimap(ChartInterface* chart, ChartTiler& tiler, ChartScaleInfo& scale_info)
	: QWidget(chart), chart_(chart), tiler_(tiler), scale_info_(scale_info)
{
	setAttribute(Qt::WA_NoSystemBackground, true);
	setAttribute(Qt::WA_TranslucentBackground, true);
	// Глобальный QSS темы красит QWidget фоном - для оверлея он должен быть прозрачным
	setStyleSheet(QStringLiteral("background: transparent; border: none;"));
	setMouseTracking(true);
	setFocusPolicy(Qt::NoFocus);
	refresh_timer_.setInterval(kRefreshMs);
	connect(&refresh_timer_, &QTimer::timeout, this, &ChartMinimap::RequestRefresh);
	resize_timer_.setSingleShot(true);
	resize_timer_.setInterval(kResizeDebounceMs);
	connect(&resize_timer_, &QTimer::timeout, this, &ChartMinimap::RequestRefresh);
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
	overview_zoomer_.EnableMaxPoolingMode(true);
}

ChartMinimap::~ChartMinimap()
{
	Shutdown();
}

void ChartMinimap::Shutdown()
{
	stopped_ = true;
	refresh_timer_.stop();
	resize_timer_.stop();
	if (worker_.joinable())
		worker_.join();
}

void ChartMinimap::EnableDarkMode(bool is_dark)
{
	// Фон карты всегда тёмный: палитра данных (белые пики) должна читаться
	// в обеих темах, как на мини-картинке прибора.
	palette_.panel_bg = QColor(14, 15, 20, 225);
	palette_.view_outline = QColor(0, 0, 0, 220);
	if (is_dark)
	{
		palette_.panel_border  = QColor(160, 160, 160, 170);
		palette_.button_bg     = QColor(32, 32, 36, 220);
		palette_.button_border = QColor(170, 170, 170, 190);
		palette_.glyph         = QColor(235, 235, 235, 240);
		palette_.view_border   = QColor(255, 255, 255, 235);
		palette_.view_fill     = QColor(255, 255, 255, 45);
	}
	else
	{
		palette_.panel_border  = QColor(90, 110, 130, 180);
		palette_.button_bg     = QColor(255, 255, 255, 230);
		palette_.button_border = QColor(70, 95, 120, 200);
		palette_.glyph         = QColor(30, 45, 60, 240);
		palette_.view_border   = QColor(255, 159, 67, 255);
		palette_.view_fill     = QColor(255, 159, 67, 70);
	}
	update();
}

void ChartMinimap::Relayout()
{
	const auto& px = scale_info_.pix_info_.chart_size_px;
	layout_.map_w = kMapWidth;
	layout_.map_h = 80;
	if (px.hor > 0 && px.vert > 0)
	{
		layout_.map_w = std::clamp(int(std::lround(px.hor * 0.20)), kMapMinWidth, kMapWidth);
		layout_.map_h = std::clamp(int(std::lround(double(layout_.map_w) * px.vert / px.hor)), kMapMinHeight, kMapMaxHeight);
	}
	const int w = layout_.expanded ? kBtnSize + kBtnGap + layout_.map_w : kBtnSize;
	const int h = layout_.expanded ? layout_.map_h : kBtnSize;
	const bool size_changed = (w != width() || h != height());
	if (size_changed)
		setFixedSize(w, h);
	move(std::max(0, px.hor - w - kEdgePad), kEdgePad);
	raise();
	if (layout_.expanded && isVisible() && size_changed)
	{
		// старую картинку растягиваем до нового размера; пересчёт - без спешки,
		// чтобы не тормозить перетаскивание рамки окна
		resize_timer_.start();
	}
	update();
}

// =====================================================================
// Фоновый обзор: запрос (GUI) -> расчёт (рабочий поток) -> результат (GUI)
// =====================================================================

// Раз в секунду (или при смене границ/размера) запускает один фоновый поток:
// штатный UpdateQimage базового тайла + кроп/масштаб через QimageZoomer.
void ChartMinimap::RequestRefresh()
{
	if (stopped_ || !layout_.expanded || !isVisible() || !chart_)
		return;
	const HorVerLim<double> world = MapWorldBounds();
	if (!(world.hor.delta() > 0.) || !(world.vert.delta() > 0.) || layout_.map_w <= 0 || layout_.map_h <= 0)
		return;
	if (rendering_.load())
		return; // прошлый обзор ещё считается - GUI не ждём, таймер повторит позже
	resize_timer_.stop();
	if (worker_.joinable())
		worker_.join(); // поток уже закончил (rendering_ == false) - join мгновенный
	const HV_Info<int> size{ layout_.map_w, layout_.map_h };
	const Limits<double> power = scale_info_.power_bounds_.load();
	rendering_ = true;
	worker_ = std::thread([this, world, size, power]() {
		const QImage image = RenderTileOverview(world, size, power);
		QMetaObject::invokeMethod(this, [this, image, world, size]() { OnRenderFinished(image, world, size); }, Qt::QueuedConnection);
		rendering_ = false;
	});
}

QImage ChartMinimap::RenderTileOverview(const HorVerLim<double>& world_bounds, const HV_Info<int>& size, const Limits<double>& power_bounds)
{
	HorVerLim<double> tile_bounds{ { 0., 0. }, { 0., 0. } };
	{
		tbb::spin_mutex::scoped_lock tile_locker(tiler_.DataMutex());
		const TileInterface::uptr& tile = tiler_.BaseGetTile();
		if (!tile)
			return QImage();
		const auto need_size = tile->GetImageSize();
		tile_bounds = tile->GetValBounds();
		if (need_size.hor == 0 || need_size.vert == 0 ||
			!(tile_bounds.hor.delta() > 0.) || !(tile_bounds.vert.delta() > 0.))
			return QImage();
		if (tile_image_.size != need_size)
		{
			tile_image_.data.resize(need_size.hor * need_size.vert);
			tile_image_.qimage = QImage((uint8_t*)tile_image_.data.data(), need_size.hor, need_size.vert, QImage::Format::Format_ARGB32);
			tile_image_.size = need_size;
		}
		tile->UpdateQimage(tile_image_, power_bounds);
	}
	return overview_zoomer_.Prepare(tile_image_.qimage, tile_bounds, world_bounds, size, false);
}

void ChartMinimap::OnRenderFinished(const QImage& image, const HorVerLim<double>& world_bounds, const HV_Info<int>& size)
{
	if (stopped_)
		return;
	if (image.isNull())
	{
		empty_world_ = world_bounds;
		return;
	}
	if (size.hor != layout_.map_w || size.vert != layout_.map_h || !(world_bounds == MapWorldBounds()))
		return;
	empty_world_ = HorVerLim<double>{ { 0., 0. }, { 0., 0. } };
	map_image_ = image;
	image_world_ = world_bounds;
	update();
}

// Картинка пересобирается только когда сменился масштаб карты (ENTER/Back/границы),
// но не на каждый ресайз - его закрывает отложенный таймер.
void ChartMinimap::EnsureImage()
{
	if (!layout_.expanded)
		return;
	const HorVerLim<double> world = MapWorldBounds();
	if (!(world.hor.delta() > 0.) || !(world.vert.delta() > 0.))
		return;
	if (map_image_.isNull() || !(image_world_ == world))
	{
		if (isVisible() && !(empty_world_ == world))
			RequestRefresh();
		else
			update();
	}
}

// =====================================================================
// Геометрия карты
// =====================================================================

QRectF ChartMinimap::ButtonRect() const
{
	return QRectF(0, 0, kBtnSize, kBtnSize);
}

QRectF ChartMinimap::MapRect() const
{
	return layout_.expanded ? QRectF(kBtnSize + kBtnGap, 0, layout_.map_w, layout_.map_h) : QRectF();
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

// =====================================================================
// Взаимодействие
// =====================================================================

void ChartMinimap::ToggleExpanded()
{
	layout_.expanded = !layout_.expanded;
	if (layout_.expanded)
		refresh_timer_.start();
	else
	{
		refresh_timer_.stop();
		resize_timer_.stop();
	}
	Relayout();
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
	next.hor  = ShiftCenter(cur.hor,  point.x() + drag_.offset_x, hor_limits);
	next.vert = ShiftCenter(cur.vert, point.y() + drag_.offset_y, vert_limits);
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
	if (drag_.active)
		setCursor(Qt::ClosedHandCursor);
	else if (ButtonRect().contains(pos))
		setCursor(Qt::PointingHandCursor);
	else if (layout_.expanded && MapRect().contains(pos))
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
	if (layout_.expanded && MapRect().contains(event->pos()) && chart_)
	{
		chart_->setFocus();
		const HorVerLim<double> view = scale_info_.val_info_.view_bounds;
		const QPointF point = MapPointToWorld(event->pos());
		const bool inside_view = view.hor.has_inside(point.x()) && view.vert.has_inside(point.y());
		drag_.offset_x = inside_view ? view.hor.mid() - point.x() : 0.;
		drag_.offset_y = inside_view ? view.vert.mid() - point.y() : 0.;
		drag_.active = true;
		setCursor(Qt::ClosedHandCursor);
		DragTo(event->pos());
		return;
	}
	QWidget::mousePressEvent(event);
}

void ChartMinimap::mouseMoveEvent(QMouseEvent* event)
{
	if (drag_.active)
	{
		DragTo(event->pos());
		return;
	}
	UpdateCursor(event->pos());
	QWidget::mouseMoveEvent(event);
}

void ChartMinimap::mouseReleaseEvent(QMouseEvent* event)
{
	if (event->button() == Qt::LeftButton && drag_.active)
	{
		DragTo(event->pos());
		drag_.active = false;
	}
	UpdateCursor(event->pos());
	QWidget::mouseReleaseEvent(event);
}

// =====================================================================
// Отрисовка
// =====================================================================

void ChartMinimap::DrawButton(QPainter& painter) const
{
	const QRectF rect = ButtonRect().adjusted(0.5, 0.5, -0.5, -0.5);
	painter.save();
	painter.setPen(QPen(palette_.button_border, 1.));
	painter.setBrush(palette_.button_bg);
	painter.drawRoundedRect(rect, 4., 4.);

	// Шеврон: вправо (свернуть) / влево (развернуть)
	const QPointF center = rect.center();
	const double dx = layout_.expanded ? 1.5 : -1.5;
	QPainterPath path;
	path.moveTo(center.x() - dx, center.y() - 3.5);
	path.lineTo(center.x() + dx, center.y());
	path.lineTo(center.x() - dx, center.y() + 3.5);
	QPen glyph_pen(palette_.glyph, 1.6);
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
	painter.fillRect(rect, palette_.panel_bg);
	if (!map_image_.isNull())
		painter.drawImage(rect, map_image_);

	if (chart_)
	{
		const HorVerLim<double> world = MapWorldBounds();
		if (world.hor.delta() > 0. && world.vert.delta() > 0. &&
			std::isfinite(world.hor.delta()) && std::isfinite(world.vert.delta()))
		{
			const QRectF view_rect = ViewRectInMap(rect, world, scale_info_.val_info_.view_bounds);
			painter.fillRect(view_rect, palette_.view_fill);
			painter.setBrush(Qt::NoBrush);
			// тёмный контур + светлая/цветная рамка: видна и на белых пиках, и на тёмном фоне
			painter.setPen(QPen(palette_.view_outline, 2.6));
			painter.drawRect(view_rect);
			painter.setPen(QPen(palette_.view_border, 1.2));
			painter.drawRect(view_rect);
		}
	}
	painter.restore();

	painter.save();
	painter.setPen(QPen(palette_.panel_border, 1.));
	painter.setBrush(Qt::NoBrush);
	painter.drawRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), 5., 5.);
	painter.restore();
}

void ChartMinimap::paintEvent(QPaintEvent* /*event*/)
{
	if (layout_.expanded)
		EnsureImage();
	QPainter painter(this);
	painter.setRenderHint(QPainter::Antialiasing, true);
	if (layout_.expanded)
		DrawMap(painter);
	DrawButton(painter);
}

// =====================================================================
// События
// =====================================================================

bool ChartMinimap::eventFilter(QObject* watched, QEvent* event)
{
	if (watched == chart_)
	{
		if (event->type() == QEvent::Resize)
		{
			if (!layout_.relayout_queued)
			{
				layout_.relayout_queued = true;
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
	layout_.relayout_queued = false;
	Relayout();
}

bool ChartMinimap::event(QEvent* event)
{
	if (event && event->type() == QEvent::ToolTip)
	{
		auto* help = static_cast<QHelpEvent*>(event);
		if (ButtonRect().contains(help->pos()))
		{
			QToolTip::showText(help->globalPos(), layout_.expanded ? QStringLiteral("collapse mini-map") : QStringLiteral("expand mini-map"), this, ButtonRect().toRect());
			return true;
		}
		QToolTip::hideText();
	}
	return QWidget::event(event);
}

void ChartMinimap::showEvent(QShowEvent* event)
{
	QWidget::showEvent(event);
	if (layout_.expanded)
	{
		refresh_timer_.start();
		resize_timer_.stop();
		Relayout();
		RequestRefresh();
	}
}

void ChartMinimap::hideEvent(QHideEvent* event)
{
	refresh_timer_.stop();
	resize_timer_.stop();
	QWidget::hideEvent(event);
}
