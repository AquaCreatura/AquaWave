#include "TilerPresenter.h"

TilerPresenter::TilerPresenter(const ChartScaleInfo& scale_info) : scale_info_(scale_info)
{
	worker_ = std::thread([this]() { RenderLoop(); });
}

TilerPresenter::~TilerPresenter()
{
	{
		std::lock_guard<std::mutex> lock(job_mutex_);
		stop_ = true;
	}
	job_cv_.notify_all();
	if (worker_.joinable())
		worker_.join();
}

void TilerPresenter::SetTarget(TileInterface* tile)
{
	target_ = tile;
	++tile_epoch_; //кадр прежнего тайла больше не публикуем
}

// Снимок того, что хотим видеть: границы тайла, вид, размер графика, шкала.
TilerPresenter::Frame TilerPresenter::MakeFrame(const HorVerLim<double>& tile_bounds) const
{
	Frame frame;
	frame.tile_bounds  = tile_bounds;
	frame.view_bounds  = scale_info_.val_info_.view_bounds;
	frame.output_size  = scale_info_.pix_info_.chart_size_px;
	frame.power_bounds = scale_info_.power_bounds_.load();
	return frame;
}

const QPixmap& TilerPresenter::Present(const HorVerLim<double>& tile_bounds)
{
	const Frame frame = MakeFrame(tile_bounds);
	//Кадр не под этот вид - заказываем поток, а пока отдаём прошлый кэш
	if (zoomer_.NeedPrepare(frame.tile_bounds, frame.view_bounds, frame.output_size, false))
		Submit(frame);
	return zoomer_.TakePixmap();
}

void TilerPresenter::Request(const HorVerLim<double>& tile_bounds)
{
	Submit(MakeFrame(tile_bounds));
}

const QPixmap& TilerPresenter::RenderNow(const HorVerLim<double>& tile_bounds, bool fast)
{
	const Frame frame = MakeFrame(tile_bounds);
	WaitIdle();					//гонки с потоком быть не должно
	RenderFrame(frame, fast);	//картинка нужна сейчас - ускоренный масштаб
	return zoomer_.TakePixmap();
}

void TilerPresenter::Submit(const Frame& frame)
{
	{
		std::lock_guard<std::mutex> lock(job_mutex_);
		if (stop_)
			return;
		pending_request_ = frame;	//последняя заявка побеждает
		pending_ = true;
	}
	job_cv_.notify_one();
}

// Дождаться, пока поток отпустит тайл (кадр прошлого состояния при этом не нужен).
void TilerPresenter::WaitIdle()
{
	std::unique_lock<std::mutex> lock(job_mutex_);
	pending_ = false; //ещё не начатую подготовку отменяем
	done_cv_.wait(lock, [this] { return !running_; });
}

void TilerPresenter::Invalidate()
{
	{
		std::lock_guard<std::mutex> lock(job_mutex_);
		pending_ = false; //кадр прошлого вида уже не нужен
	}
	zoomer_.Invalidate();
}

void TilerPresenter::Clear()
{
	{
		std::lock_guard<std::mutex> lock(job_mutex_);
		pending_ = false;
	}
	zoomer_.Clear(); //готового кадра прошлого состояния больше нет
}

bool TilerPresenter::HasFrame()
{
	return zoomer_.HasImage();
}

// Один кадр: полный тайл (1:1) и кроп под вид. И поток, и синхронный путь идут
// через эту функцию - разница только в том, кто её зовёт и с каким fast.
bool TilerPresenter::RenderFrame(const Frame& frame, bool fast)
{
	//1. Замок тайла - только на работу с самим тайлом: пока он держится, GUI
	//   не может положить данные, поэтому кроп и масштаб считаем уже без него
	uint64_t epoch = 0;
	bool data_changed = false;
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
	}

	if (!data_changed && !zoomer_.NeedPrepare(frame.tile_bounds, frame.view_bounds, frame.output_size, fast))
		return false;

	//2. Сначала кадр, потом кэш: GUI видит либо прошлый кадр, либо готовый новый
	QImage prepared = zoomer_.Prepare(base_.qimage, frame.tile_bounds, frame.view_bounds, frame.output_size, fast);

	//3. Публикуем под замком: пока считали, тайл могли сменить - кадр уже не тот
	{
		tbb::spin_mutex::scoped_lock tile_locker(tile_mutex_);
		if (epoch != tile_epoch_)
			return false;
		zoomer_.Publish(std::move(prepared), frame.tile_bounds, frame.view_bounds, frame.output_size, fast);
	}
	return true;
}

//Тело рабочего потока: ждёт заявку и готовит по ней кадр.
void TilerPresenter::RenderLoop()
{
	std::unique_lock<std::mutex> lock(job_mutex_);
	for (;;)
	{
		job_cv_.wait(lock, [this] { return stop_ || pending_; });
		if (stop_)
			return;

		const Frame frame = pending_request_;
		pending_ = false;
		running_ = true;
		lock.unlock();

		RenderFrame(frame, false);

		lock.lock();
		running_ = false;
		done_cv_.notify_all();
	}
}