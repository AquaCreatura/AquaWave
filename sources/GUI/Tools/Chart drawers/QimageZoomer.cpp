#include "QimageZoomer.h"

#include "GUI/Tools/gui_conversions.h"

#include <algorithm>

using namespace aqua_gui;

void QimageZoomer::EnableMaxPoolingMode(bool do_enable)
{
	need_max_pooling_ = do_enable;
}

// Качественный кэш лучше чернового, поэтому черновой запрос его не пересобирает.
bool QimageZoomer::NeedPrepare(const HorVerLim<double>& full_value_bounds,
                               const HorVerLim<double>& target_value_bounds,
                               const HV_Info<int>& target_output_size,
                               bool fast) const
{
	tbb::spin_mutex::scoped_lock scoped_locker(cache_mutex_);
	if (!cached_valid_ || cached_image_.isNull())
		return true;
	if (cached_fast_ && !fast)
		return true;
	if (!cached_fast_ && fast)
		return false;
	return !(cached_full_ == full_value_bounds &&
	         cached_view_ == target_value_bounds &&
	         cached_size_ == target_output_size);
}

QImage QimageZoomer::Prepare(const QImage& base_qimage,
                             const HorVerLim<double>& full_value_bounds,
                             const HorVerLim<double>& target_value_bounds,
                             const HV_Info<int>& target_output_size,
                             bool fast) const
{
	if (base_qimage.isNull() || target_output_size.hor <= 0 || target_output_size.vert <= 0)
		return QImage();

	const HV_Info<Limits<int>> crop = CalculatePixelCropBounds(base_qimage.width(), base_qimage.height(),
	                                                           full_value_bounds, target_value_bounds);
	const int src_width  = crop.hor.delta();
	const int src_height = crop.vert.delta();
	if (src_width <= 0 || src_height <= 0)
		return QImage();

	QImage cropped = base_qimage.copy(crop.hor.low, base_qimage.height() - crop.vert.high, src_width, src_height);

	if (need_max_pooling_ && (double(target_output_size.hor) / cropped.width() < 1.2 ||
	                          double(target_output_size.vert) / cropped.height() < 1.2))
		return MaxPoolingScale(cropped, target_output_size);

	return cropped.scaled(target_output_size.hor, target_output_size.vert, Qt::IgnoreAspectRatio,
	                      fast ? Qt::FastTransformation : Qt::SmoothTransformation);
}

void QimageZoomer::Publish(QImage prepared,
                           const HorVerLim<double>& full_value_bounds,
                           const HorVerLim<double>& target_value_bounds,
                           const HV_Info<int>& target_output_size,
                           bool fast)
{
	tbb::spin_mutex::scoped_lock scoped_locker(cache_mutex_);
	cached_image_.swap(prepared); //обмен без копирования; старый кадр умрёт уже вне замка
	cached_full_  = full_value_bounds;
	cached_view_  = target_value_bounds;
	cached_size_  = target_output_size;
	cached_fast_  = fast;
	cached_valid_ = true;
	++cache_version_;
}

void QimageZoomer::Invalidate()
{
	tbb::spin_mutex::scoped_lock scoped_locker(cache_mutex_);
	cached_valid_ = false; //кадр остаётся на экране, но под этот вид его надо пересобрать
}

void QimageZoomer::Refresh(const QImage& base_qimage,
                           const HorVerLim<double>& full_value_bounds,
                           const HorVerLim<double>& target_value_bounds,
                           const HV_Info<int>& target_output_size,
                           bool fast)
{
	Publish(Prepare(base_qimage, full_value_bounds, target_value_bounds, target_output_size, fast),
		full_value_bounds, target_value_bounds, target_output_size, fast);
}

const QPixmap& QimageZoomer::TakePixmap()
{
	QImage image;
	uint64_t version = 0;
	{
		tbb::spin_mutex::scoped_lock scoped_locker(cache_mutex_);
		if (cache_version_ == pixmap_version_)
			return cached_pixmap_;
		image   = cached_image_;
		version = cache_version_;
	}

	cached_pixmap_ = image.isNull() ? QPixmap() : QPixmap::fromImage(image);
	pixmap_version_ = version;
	return cached_pixmap_;
}

bool QimageZoomer::HasImage() const
{
	tbb::spin_mutex::scoped_lock scoped_locker(cache_mutex_);
	return !cached_image_.isNull();
}

void QimageZoomer::Clear()
{
	tbb::spin_mutex::scoped_lock scoped_locker(cache_mutex_);
	cached_image_ = QImage();
	cached_fast_ = false;
	cached_valid_ = false;
	++cache_version_;
}

QImage QimageZoomer::MaxPoolingScale(const QImage& base_qimage, HV_Info<int> target)
{
	if (base_qimage.isNull() || target.hor <= 0 || target.vert <= 0)
		return QImage();

	QImage src = base_qimage.format() == QImage::Format_ARGB32
		? base_qimage : base_qimage.convertToFormat(QImage::Format_ARGB32);
	const int src_w = src.width();
	const int src_h = src.height();

	if (src_w == target.hor && src_h == target.vert)
		return src.copy();

	QImage result(target.hor, target.vert, QImage::Format_ARGB32);
	if (result.isNull())
		return QImage();

	// Каждому пикселю цели - ячейка исходника [left, right) x [top, bottom);
	// при увеличении ячейка вырождается в один пиксель (дублирование).
	for (int y = 0; y < target.vert; ++y) {
		int top = (y * src_h) / target.vert;
		int bottom = ((y + 1) * src_h) / target.vert;
		if (bottom <= top)
			bottom = top + 1;
		top = std::clamp(top, 0, src_h - 1);
		bottom = std::clamp(bottom, top + 1, src_h);

		QRgb* dst_line = reinterpret_cast<QRgb*>(result.scanLine(y));
		for (int x = 0; x < target.hor; ++x) {
			int left = (x * src_w) / target.hor;
			int right = ((x + 1) * src_w) / target.hor;
			if (right <= left)
				right = left + 1;
			left = std::clamp(left, 0, src_w - 1);
			right = std::clamp(right, left + 1, src_w);

			int max_brightness = -1;
			QRgb best_pixel = 0;
			for (int row = top; row < bottom; ++row) {
				const QRgb* src_line = reinterpret_cast<const QRgb*>(src.constScanLine(row));
				for (int i = left; i < right; ++i) {
					const QRgb pixel = src_line[i];
					const int brightness = LUT_HSV_Instance::RgbToDensityFast(pixel);
					if (brightness > max_brightness) {
						max_brightness = brightness;
						best_pixel = pixel;
					}
				}
			}
			dst_line[x] = best_pixel;
		}
	}

	return result;
}

// Мировые диапазоны -> пиксельные границы кропа. Y в QImage растёт вниз.
HV_Info<Limits<int>> QimageZoomer::CalculatePixelCropBounds(
	int img_width, int img_height,
	const HV_Info<Limits<double>>& full_val_bounds,
	const HV_Info<Limits<double>>& target_val_bounds) const
{
	// Clamp values to prevent division by zero or extreme ratios if ranges are invalid.
	auto safe_span = [](double low, double high) {
		double span = high - low;
		return (span == 0.0) ? 1.0 : span; // Prevent division by zero
	};

	double full_h_span = safe_span(full_val_bounds.hor.low, full_val_bounds.hor.high);
	double full_v_span = safe_span(full_val_bounds.vert.low, full_val_bounds.vert.high);

	// Horizontal
	// The ratio of the target range within the full range.
	double h_start_ratio = (target_val_bounds.hor.low - full_val_bounds.hor.low) / full_h_span;
	double h_end_ratio = (target_val_bounds.hor.high - full_val_bounds.hor.low) / full_h_span;

	int pixel_h_low = static_cast<int>(h_start_ratio * img_width);
	int pixel_h_high = static_cast<int>(h_end_ratio * img_width);

	// Vertical
	double v_start_ratio = (target_val_bounds.vert.low - full_val_bounds.vert.low) / full_v_span;
	double v_end_ratio = (target_val_bounds.vert.high - full_val_bounds.vert.low) / full_v_span;

	int pixel_v_low = static_cast<int>(v_start_ratio * img_height);
	int pixel_v_high = static_cast<int>(v_end_ratio * img_height);

	// Ensure valid pixel bounds within the image dimensions
	auto clamp_pixel = [](int val, int max_dim) {
		return std::min(std::max(0, val), max_dim);
	};

	pixel_h_low = clamp_pixel(pixel_h_low, img_width);
	pixel_h_high = clamp_pixel(pixel_h_high, img_width);
	if (pixel_h_high < pixel_h_low) std::swap(pixel_h_low, pixel_h_high); // Ensure low <= high
	if (pixel_h_high == pixel_h_low) pixel_h_high = std::min(pixel_h_low + 1, img_width); // Ensure at least 1px width, if possible

	pixel_v_low = clamp_pixel(pixel_v_low, img_height);
	pixel_v_high = clamp_pixel(pixel_v_high, img_height);
	if (pixel_v_high < pixel_v_low) std::swap(pixel_v_low, pixel_v_high); // Ensure low <= high
	if (pixel_v_high == pixel_v_low) pixel_v_high = std::min(pixel_v_low + 1, img_height); // Ensure at least 1px height, if possible

	return { { pixel_h_low, pixel_h_high }, { pixel_v_low, pixel_v_high } };
}