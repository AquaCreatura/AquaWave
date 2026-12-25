#include "TilerPresenter.h"

#include "ChartTiler.h"

TilerPresenter::TilerPresenter(const ChartScaleInfo& scale_info, ChartTiler* tiler) : scale_info_(scale_info), tiler_(tiler)
{
}

TilerPresenter::~TilerPresenter()
{
	WaitIdle();
}

void TilerPresenter::SetTarget(TileInterface* tile)
{
	target_ = tile;
	++tile_epoch_; //кадр прежнего тайла больше не публикуем
}

// Снимок того, что хотим видеть: границы графика, вид, размер графика, шкала.
TilerPresenter::Frame TilerPresenter::MakeFrame() const
{
	Frame frame;
	frame.base_bounds  = scale_info_.val_info_.min_max_bounds;
	frame.view_bounds  = scale_info_.val_info_.view_bounds;
	frame.output_size  = scale_info_.pix_info_.chart_size_px;
	frame.power_bounds = scale_info_.power_bounds_.load();
	return frame;
}

const QPixmap& TilerPresenter::Present()
{
	const Frame frame = MakeFrame();
	//Кадр не под этот вид - заказываем поток, а пока отдаём прошлый кэш
	if (zoomer_.NeedPrepare(frame.view_bounds, frame.output_size, false))
		StartRender(frame);
	return zoomer_.TakePixmap();
}

void TilerPresenter::Request()
{
	StartRender(MakeFrame());
}

bool TilerPresenter::CachedView(HorVerLim<double>& view) const
{
	return zoomer_.CachedPixmapView(view);
}

// Разовая фоновая отрисовка кадра (как у фона ImageBG): без постоянного потока
// и очереди - пока прошлый кадр считается, новый просто закажется следующим тиком.
void TilerPresenter::StartRender(const Frame& frame)
{
	std::lock_guard<std::mutex> lock(render_mutex_);
	if (rendering_.load())
		return;
	if (render_thread_.joinable())
		render_thread_.join(); // поток уже закончил (rendering_ == false) - join мгновенный
	rendering_ = true;
	render_thread_ = std::thread([this, frame]() {
		RenderFrame(frame);
		rendering_ = false;
	});
}

void TilerPresenter::WaitIdle()
{
	std::lock_guard<std::mutex> lock(render_mutex_);
	if (render_thread_.joinable())
		render_thread_.join();
}

void TilerPresenter::Invalidate()
{
	zoomer_.Invalidate();
}

void TilerPresenter::Clear()
{
	zoomer_.Clear(); //готового кадра прошлого состояния больше нет
}

// Один кадр: переключение тайла под вид, полный тайл (1:1) и кроп под вид.
bool TilerPresenter::RenderFrame(const Frame& frame)
{
	//0. Тайлы переключаем здесь же, в рабочем потоке: GUI в это время показывает
	//   готовый прошлый кадр из кэша и не ждёт тяжёлую пересборку тайла.
	tiler_->UpdateBounds(frame.view_bounds, frame.base_bounds);

	//1. Замок тайла - только на работу с самим тайлом: пока он держится, GUI
	//   не может положить данные, поэтому кроп и масштаб считаем уже без него
	uint64_t epoch = 0;
	bool data_changed = false;
	HorVerLim<double> tile_bounds;
	{
		tbb::spin_mutex::scoped_lock tile_locker(tile_mutex_);
		if (!target_)
			return false;

		const auto need_size = target_->GetImageSize();
		if (need_size.hor == 0 || need_size.vert == 0)
			return false;

		epoch = tile_epoch_;
		if (base_.size != need_size)
		{
			base_.data.resize(need_size.hor * need_size.vert);
			base_.qimage = QImage((uint8_t*)base_.data.data(), need_size.hor, need_size.vert, QImage::Format::Format_ARGB32);
			base_.size = need_size;
			zoomer_.Clear(); //база другая - кроп прошлой базы не годится
		}

		data_changed = target_->is_data_updated_.exchange(false);
		if (data_changed)
			target_->UpdateQimage(base_, frame.power_bounds);
		tile_bounds = target_->GetValBounds();
	}

	if (!data_changed && !zoomer_.NeedPrepare(frame.view_bounds, frame.output_size, false))
		return false;

	//2. Сначала кадр, потом кэш: GUI видит либо прошлый кадр, либо готовый новый
	QImage prepared = zoomer_.Prepare(base_.qimage, tile_bounds, frame.view_bounds, frame.output_size, false);

	//3. Публикуем под замком: пока считали, тайл могли сменить - кадр уже не тот
	{
		tbb::spin_mutex::scoped_lock tile_locker(tile_mutex_);
		if (epoch != tile_epoch_)
			return false;
		zoomer_.Publish(std::move(prepared), frame.view_bounds, frame.output_size, false);
	}
	return true;
}
