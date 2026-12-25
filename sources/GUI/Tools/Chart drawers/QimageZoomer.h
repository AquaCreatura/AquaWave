#pragma once
#include "GUI/gui_defs.h"

#include <cstdint>

#include <qimage.h>
#include <qpixmap.h>
#ifdef emit
#undef emit
#endif
#include <tbb/spin_mutex.h>
#define emit

namespace aqua_gui
{

// Кроп базовой картинки под текущий вид с кэшем готового кадра.
//
// Тяжёлая часть (кроп + масштабирование) считается в рабочем потоке и кладётся
// в кэш; GUI поток забирает готовый кадр. Кэш картинки прикрыт spin_mutex, чтобы
// отрисовка и GUI работали с одним объектом: один обновляет, другой забирает.
// QPixmap создаётся только в GUI потоке (Qt не разрешает иначе) - из готовой
// картинки это дешёвая операция.
class QimageZoomer
{
public:
	void EnableMaxPoolingMode(bool do_enable);

	// Нужно ли пересобрать кэш под этот вид. fast=true (черновой кадр) не
	// пересобирает уже готовый качественный кэш.
	bool NeedPrepare(const HorVerLim<double>& target_value_bounds,
	                 const HV_Info<int>& target_output_size,
	                 bool fast) const;

	// Кадр под вид: кроп базы по мировым границам и масштаб до размера графика.
	// Тяжёлая часть - зовётся там, где рисуем (рабочий поток), замок кэша не держит.
	QImage Prepare(const QImage& base_qimage,
	               const HorVerLim<double>& full_value_bounds,
	               const HorVerLim<double>& target_value_bounds,
	               const HV_Info<int>& target_output_size,
	               bool fast) const;

	// Опубликовать готовый кадр в кэш: под spin_mutex только обмен, поэтому GUI
	// поток продолжает забирать прошлый кадр, пока считается новый.
	void Publish(QImage prepared,
	             const HorVerLim<double>& target_value_bounds,
	             const HV_Info<int>& target_output_size,
	             bool fast);

	// Кадр под этот вид больше не годится, но прошлый ещё показываем: экран не
	// должен мерцать пустотой, пока рабочий поток готовит новый кадр.
	void Invalidate();

	// Собрать и опубликовать одним вызовом (когда кэш не нужен никому другому).
	void Refresh(const QImage& base_qimage,
	             const HorVerLim<double>& full_value_bounds,
	             const HorVerLim<double>& target_value_bounds,
	             const HV_Info<int>& target_output_size,
	             bool fast);

	// Забрать кэш картинкой (GUI поток).
	const QPixmap& TakePixmap();
	// Вид, для которого подготовлен текущий cached_pixmap_ (GUI поток).
	bool CachedPixmapView(HorVerLim<double>& view) const;

	void Clear();

	// 2D max-pooling: ярчайший пиксель в ячейке исходника для каждого пикселя цели.
	static QImage MaxPoolingScale(const QImage& base_qimage, HV_Info<int> target_output_size);

protected:
	// Пиксельные границы кропа: мировые диапазоны -> индексы базовой картинки.
	HV_Info<Limits<int>> CalculatePixelCropBounds(int img_width, int img_height,
		const HV_Info<Limits<double>>& full_val_bounds,
		const HV_Info<Limits<double>>& target_val_bounds) const;

private:
	mutable tbb::spin_mutex	cache_mutex_;	// кэш кадра: пишет отрисовка, читает GUI
	QImage					cached_image_;
	HorVerLim<double>		cached_view_{ { 0., 0. }, { 0., 0. } };
	HV_Info<int>			cached_size_{ 0, 0 };
	bool					cached_fast_{ false };
	bool					cached_valid_{ false };	// кадр соответствует cached_full_/cached_view_
	uint64_t				cache_version_{ 0 };

	QPixmap					cached_pixmap_;	// только GUI поток
	HorVerLim<double>		pixmap_view_{ { 0., 0. }, { 0., 0. } };
	bool					pixmap_has_view_{ false };
	uint64_t				pixmap_version_{ 0 };
	bool					need_max_pooling_{ false };
};

} // namespace aqua_gui