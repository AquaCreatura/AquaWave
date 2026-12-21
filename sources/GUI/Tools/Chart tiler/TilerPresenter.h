#pragma once
#include "GUI/Tools/Chart drawers/QimageZoomer.h"
#include "Units/TileInterface.h"

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

using namespace aqua_gui;

// Отрисовка кадра тайла для ChartTiler.
//
// Всё тяжёлое (полный кадр тайла и кроп под текущий вид) считается в рабочем
// потоке: поток получает заявку, рисует base_ и публикует готовый кроп в
// QimageZoomer. GUI поток только заказывает кадр (Present) и забирает уже
// опубликованный кэш - замка отрисовки он не ждёт.
// Синхронный путь (RenderNow) остаётся на случай, когда вид вышел за границы
// тайла и картинка нужна прямо сейчас: тогда поток сначала останавливается, а
// кадр рисуется на месте с ускоренным масштабом (fast).
class TilerPresenter
{
public:
	TilerPresenter(const ChartScaleInfo& scale_info);
	~TilerPresenter();

	// Замок тайла: его держат и замены тайлов (ChartTiler), и отрисовка кадра.
	tbb::spin_mutex& TileMutex() const { return tile_mutex_; }
	// Что рисуем. Вызывать под TileMutex - тайл меняется вместе с этим замком.
	void SetTarget(TileInterface* tile);
	void EnableMaxPoolingMode(bool do_enable) { zoomer_.EnableMaxPoolingMode(do_enable); }

	// Асинхронно: отдать текущий кэш и, если он не под этот вид, заказать кадр
	// в потоке. Первый кадр после смены вида будет от прошлого вида.
	const QPixmap& Present(const HorVerLim<double>& tile_bounds);
	// Заказать кадр: даже если кэш под этот вид, данные могли обновиться -
	// поток сам решит, есть ли что рисовать.
	void Request(const HorVerLim<double>& tile_bounds);
	// Кадр нужен прямо сейчас: дождаться потока и нарисовать здесь.
	const QPixmap& RenderNow(const HorVerLim<double>& tile_bounds, bool fast);

	// Дождаться, пока поток отпустит тайл: заявка, которую он ещё не начал,
	// при этом отменяется.
	void WaitIdle();
	// Кэш устарел (сменился тайл): прошлый кадр остаётся на экране, пока поток не
	// опубликует новый - иначе на переходе между тайлами экран мигает пустотой.
	void Invalidate();
	// Кадр прошлого состояния не нужен вовсе (сброс графика).
	void Clear();
	bool HasFrame();

private:
	// Всё, что нужно кадру. Снимок делается в GUI потоке, читается в рабочем.
	struct Frame
	{
		HorVerLim<double>	tile_bounds{ { 0., 0. }, { 0., 0. } };
		HorVerLim<double>	view_bounds{ { 0., 0. }, { 0., 0. } };
		HV_Info<int>		output_size{ 0, 0 };
		Limits<double>		power_bounds{ 0., 0. };
	};

	Frame	MakeFrame(const HorVerLim<double>& tile_bounds) const;
	// Опубликовать заявку (последняя заявка побеждает) и разбудить поток.
	void	Submit(const Frame& frame);
	// Полный кадр тайла в base_ и кроп в кэш зума. Замок тайла берёт сама и
	// только на время работы с тайлом - вызывающий его держать не должен.
	bool	RenderFrame(const Frame& frame, bool fast);
	void	RenderLoop();

	dynamic_qimage			base_;				// полный кадр тайла (видит только отрисовка)
	TileInterface*			target_{ nullptr };	// под tile_mutex_
	QimageZoomer			zoomer_;
	const ChartScaleInfo&	scale_info_;

	mutable tbb::spin_mutex	tile_mutex_;
	uint64_t				tile_epoch_{ 0 };	// под tile_mutex_: сменился тайл - старый кадр не публикуем

	std::thread				worker_;
	std::mutex				job_mutex_;			// заявка и состояние потока
	std::condition_variable	job_cv_;
	std::condition_variable	done_cv_;
	Frame					pending_request_;
	bool					pending_{ false };
	bool					running_{ false };
	bool					stop_{ false };
};