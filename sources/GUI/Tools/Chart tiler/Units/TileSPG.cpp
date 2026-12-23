#include "TileSPG.h"

#include "GUI/Tools/gui_conversions.h"

TileSPG::TileSPG() {
	tile_kind_ = TileKind::kSpg;
	is_rotated_ = true;
}

void TileSPG::SetData(const draw_data & passed_draw)
{
	const auto& passed_freq = passed_draw.freq_bounds;
	const auto& src_data = passed_draw.data;
	//По вертикали время, по горизонтале - частота
	//Проецируем диапазон мировых координат на диапазон данных
	auto make_range = [](const Limits<double>& from, const Limits<double>& to, size_t to_size) -> Limits<size_t> {
		auto to_idx = [&](double val) {
			long idx = static_cast<long>(std::floor(to.pos(val) * to_size));
			return static_cast<size_t>(std::clamp(idx, 0L, static_cast<long>(to_size - 1)));
		};
		return { to_idx(from.low), to_idx(from.high) };
	};
	//Какая часть от диапазона входных данных лежит внутри нашего тайла (проецируем диапазон тайла на данные)
	auto passed_cut_range = make_range(val_bounds_.hor, passed_freq, src_data.size());
	//Какая часть от диапазона тайла лежит внутри диапазона входных данных (проецируем входной диапазон на тайлы - обычно 100%)
	auto tile_draw_bounds = make_range(passed_freq, val_bounds_.hor, data_size_.hor);

	// delta() == 0 сразу отсекает пустые или некорректные диапазоны
	if (passed_cut_range.delta() == 0 || tile_draw_bounds.delta() == 0) return;

	SetDataToRow(src_data.data() + passed_cut_range.low, passed_cut_range.delta(), tile_draw_bounds, passed_draw.time_pos, true);
}
void TileSPG::UpdateFromTile(const TileInterface* passed_tile) {
	const auto* src = static_cast<const TileSPG*>(passed_tile);

	// Вспомогательная функция: значение -> индекс в сетке
	auto to_index = [](const Limits<double>& bounds, size_t size, double value) -> size_t {
		long idx = static_cast<long>(std::floor(bounds.pos(value) * size));
		return static_cast<size_t>(std::clamp(idx, 0L, static_cast<long>(size - 1)));
	};
	const bool is_relevant = passed_tile->val_bounds_.hor == val_bounds_.hor;
	for (size_t src_row = 0; src_row < src->data_size_.vert; ++src_row) {
		if (src->pos_vec_[src_row] < 0.f) continue;

		double time = src->pos_vec_[src_row];
		if (!val_bounds_.vert.has_inside(time)) continue;

		size_t dst_row = static_cast<size_t>(std::floor(val_bounds_.vert.pos(time) * data_size_.vert));
		if (pos_vec_[dst_row] > 0.f) continue;

		// Пересечение частотных диапазонов
		Limits<double> overlap{
			std::max(val_bounds_.hor.low, src->val_bounds_.hor.low),
			std::min(val_bounds_.hor.high, src->val_bounds_.hor.high)
		};
		if (overlap.delta() <= 0) continue;
		// Диапазоны индексов в исходных и целевых данных (high эксклюзивный)
		Limits<size_t> src_indices{
			to_index(src->val_bounds_.hor, src->data_size_.hor, overlap.low),
			to_index(src->val_bounds_.hor, src->data_size_.hor, overlap.high) + 1
		};
		Limits<size_t> dst_indices{
			to_index(val_bounds_.hor, data_size_.hor, overlap.low),
			to_index(val_bounds_.hor, data_size_.hor, overlap.high) + 1
		};

		const float* src_data_ptr = src->data_.data() + src_row * src->data_size_.hor + src_indices.low;
		SetDataToRow(src_data_ptr, src_indices.delta(), dst_indices, time, is_relevant);
	}
}

void TileSPG::UpdateQimage(dynamic_qimage & dyn_qimage, const Limits<double> &power_bounds)
{
	const int src_height = data_size_.vert;
	const int src_width = data_size_.hor;

	const int passed_height = dyn_qimage.size.vert;
	const int passed_width = dyn_qimage.size.hor;

	float *src_data = data_.data();
	argb_t *qimage_ptr = dyn_qimage.data.data();
	for (int passed_y = 0; passed_y < passed_height; passed_y++)
	{
		double last_good_value = power_bounds.low - 1.;
		for (int passed_x = 0; passed_x < passed_width; passed_x++)
		{
			const int base_x_freq = passed_height - passed_y;
			const int base_y_time = passed_x;
			double value_db = src_data[base_y_time * src_width + base_x_freq];
			if (pos_vec_[base_y_time] >= 0.f) last_good_value = value_db;
			else value_db = last_good_value;
			*(qimage_ptr++) = NormValueToColor(value_db, power_bounds);
		}
	}
}


void TileSPG::SetDataToRow(const float * passed_data, int data_size, const Limits<size_t> dst_bounds, double time_pos, const bool is_relevant)
{
	const auto &img_width = data_size_.hor;
	const double pos_ratio = val_bounds_.vert.pos(time_pos);
	const int res_idx = std::floor(pos_ratio * data_size_.vert);

	if (!val_bounds_.vert.has_inside(time_pos) || res_idx < 0 || relevant_vec_[res_idx])
		return;

	const double norm_koeff = double(data_size) / (dst_bounds.delta() - 1);
	float* raw_ptr = &data_[res_idx * img_width];
	ippsZero_32f(raw_ptr, img_width);
	for (int x_idx = dst_bounds.low; x_idx < dst_bounds.high; x_idx++)
	{
		const auto passed_data_index = int((x_idx - dst_bounds.low) * norm_koeff);
		raw_ptr[x_idx] = passed_data[passed_data_index];
	}
	is_data_updated_ = true;
	relevant_vec_[res_idx] = is_relevant;
	pos_vec_[res_idx] = time_pos;
}

// Мини-карта: max-pooling сетки плотностей (X - время, Y - частота, сверху
// high), чтобы не терять отдельные строки при уменьшении. В тайле оси
// повёрнуты: val_bounds_.hor - частота, val_bounds_.vert - время.
bool TileSPG::DrawOverview(QImage& image, const HorVerLim<double>& world_bounds, const Limits<double>& power_bounds) const
{
	const int out_w = image.width();
	const int out_h = image.height();
	const int freq_cols = static_cast<int>(data_size_.hor);
	const int time_rows = static_cast<int>(data_size_.vert);
	if (out_w <= 0 || out_h <= 0 || freq_cols <= 0 || time_rows <= 0 || data_.empty())
		return false;
	if (!(world_bounds.hor.delta() > 0.) || !(world_bounds.vert.delta() > 0.))
		return false;
	if (!(power_bounds.delta() > 0.))
		return false;
	// После Reset и до прихода первых строк картинка невалидна
	bool has_rows = false;
	for (int row = 0; row < time_rows; ++row)
		if (pos_vec_[row] >= 0.f) { has_rows = true; break; }
	if (!has_rows)
		return false;
	const double time_delta = world_bounds.hor.delta();
	const double freq_delta = world_bounds.vert.delta();
	for (int y = 0; y < out_h; ++y)
	{
		const double freq_high = world_bounds.vert.high - double(y) / out_h * freq_delta;
		const double freq_low  = world_bounds.vert.high - double(y + 1) / out_h * freq_delta;
		const double fh = val_bounds_.hor.pos(freq_high);
		const double fl = val_bounds_.hor.pos(freq_low);
		if (!(fh >= 0. && fl <= 1.))
			continue;
		// Последняя колонка сетки не заполняется SetDataToRow (служебный ноль 0 дБ) -
		// в обзор её не берём, иначе в кадре появляется яркая ложная полоса.
		const int max_col = std::max(0, freq_cols - 2);
		const int col0 = std::clamp(static_cast<int>(std::max(fl, 0.) * freq_cols), 0, max_col);
		const int col1 = std::clamp(static_cast<int>(std::min(fh, 1.) * freq_cols), col0, max_col);
		argb_t* line = reinterpret_cast<argb_t*>(image.scanLine(y));
		for (int x = 0; x < out_w; ++x)
		{
			const double time0 = world_bounds.hor.low + double(x) / out_w * time_delta;
			const double time1 = world_bounds.hor.low + double(x + 1) / out_w * time_delta;
			const double t0 = val_bounds_.vert.pos(time0);
			const double t1 = val_bounds_.vert.pos(time1);
			if (!(t1 >= 0. && t0 <= 1.))
				continue;
			const int row0 = std::clamp(static_cast<int>(std::max(t0, 0.) * time_rows), 0, time_rows - 1);
			const int row1 = std::clamp(static_cast<int>(std::min(t1, 1.) * time_rows), row0, time_rows - 1);
			bool has_value = false;
			double peak = 0.;
			for (int row = row0; row <= row1; ++row)
			{
				if (pos_vec_[row] < 0.f)
					continue;
				const float* src = &data_[row * freq_cols];
				for (int col = col0; col <= col1; ++col)
				{
					const double value = src[col];
					if (!has_value || value > peak)
					{
						peak = value;
						has_value = true;
					}
				}
			}
			if (has_value)
				line[x] = NormValueToColor(peak, power_bounds);
		}
	}
	return true;
}

void TileSPG::Reset()
{
	data_.clear();
	data_.resize(data_size_.hor * data_size_.vert, 0);
	relevant_vec_.assign(data_size_.vert, false);
	pos_vec_.assign(data_size_.vert, -1.);
}


