#pragma once
#include "GUI/Tools/Chart drawers/QimageZoomer.h"
#include "Units/TileInterface.h"

#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>

using namespace aqua_gui;

class ChartTiler;

// Отрисовка кадра тайла для ChartTiler.
//
// Всё тяжёлое (переключение тайлов, полный кадр тайла и кроп под текущий вид)
// считается в рабочем потоке: поток получает заявку, рисует base_ и публикует
// готовый кроп в QimageZoomer. GUI поток только заказывает кадр (Present) и
// забирает уже опубликованный кэш - отрисовки он не ждёт.
class TilerPresenter
{
public:
	TilerPresenter(const ChartScaleInfo& scale_info, ChartTiler* tiler);
	~TilerPresenter();

	// Замок тайла: его держат и замены тайлов (ChartTiler), и отрисовка кадра.
	tbb::spin_mutex& TileMutex() const { return tile_mutex_; }
	// Что рисуем. Вызывать под TileMutex - тайл меняется вместе с этим замком.
	void SetTarget(TileInterface* tile);
	void EnableMaxPoolingMode(bool do_enable) { zoomer_.EnableMaxPoolingMode(do_enable); }

	// Асинхронно: отдать текущий кэш и, если он не под этот вид, заказать кадр
	// в потоке. Первый кадр после смены вида будет от прошлого вида.
	const QPixmap& Present();
	// Заказать кадр: даже если кэш под этот вид, данные могли обновиться -
	// поток сам решит, есть ли что рисовать.
	void Request();
	// Вид, для которого подготовлен текущий pixmap (для сдвига/зума старого кадра).
	bool CachedView(HorVerLim<double>& view) const;

	// Дождаться фоновой отрисовки кадра (вызывается из Reset и деструктора).
	void WaitIdle();
	// Кэш устарел (сменился тайл): прошлый кадр остаётся на экране, пока поток не
	// опубликует новый - иначе на переходе между тайлами экран мигает пустотой.
	void Invalidate();
	// Кадр прошлого состояния не нужен вовсе (сброс графика).
	void Clear();

private:
	// Всё, что нужно кадру. Снимок делается в GUI потоке, читается в рабочем.
	struct Frame
	{
		HorVerLim<double>	base_bounds{ { 0., 0. }, { 0., 0. } };
		HorVerLim<double>	view_bounds{ { 0., 0. }, { 0., 0. } };
		HV_Info<int>		output_size{ 0, 0 };
		Limits<double>		power_bounds{ 0., 0. };
	};

	Frame	MakeFrame() const;
	// Запустить разовую фоновую отрисовку кадра (как ImageBG: один поток на заявку).
	void	StartRender(const Frame& frame);
	// Полный кадр тайла в base_ и кроп в кэш зума. Замок тайла берёт сама и
	// только на время работы с тайлом - вызывающий его держать не должен.
	bool	RenderFrame(const Frame& frame);

	dynamic_qimage			base_;				// полный кадр тайла (видит только отрисовка)
	TileInterface*			target_{ nullptr };	// под tile_mutex_
	QimageZoomer			zoomer_;
	const ChartScaleInfo&	scale_info_;
	ChartTiler*				tiler_{ nullptr };

	mutable tbb::spin_mutex	tile_mutex_;
	uint64_t				tile_epoch_{ 0 };	// под tile_mutex_: сменился тайл - старый кадр не публикуем

	std::thread				render_thread_;
	std::atomic<bool>		rendering_{ false };
	// StartRender/Request может прийти из потока-источника данных (Refresh),
	// а WaitIdle/Reset/Present - из GUI. Без замка один поток мог заменить
	// render_thread_, пока другой уже вызывает join -> std::system_error.
	mutable std::mutex		render_mutex_;
};