#include "WaterfallTile.h"

#include "GUI/Tools/gui_conversions.h"

#include <ipps.h>

#include <algorithm>
#include <cmath>

using namespace aqua_gui;

WaterfallTile::WaterfallTile()
{
	// Frequency horizontal (zoomable), time vertical (fixed rolling window).
	tile_kind_  = TileKind::kWaterfall;
	is_rotated_ = false;
}

// Map a world frequency value to a column index in [0, cols-1].
static size_t FreqToCol(const Limits<double>& freq_range, size_t cols, double f)
{
	if (cols == 0) return 0;
	const double frac = freq_range.delta() > 0. ? (f - freq_range.low) / freq_range.delta() : 0.;
	const long idx = static_cast<long>(std::floor(frac * cols));
	return static_cast<size_t>(std::clamp(idx, 0L, static_cast<long>(cols) - 1));
}

void WaterfallTile::CopyRow(int dst_row, int src_row)
{
	const size_t cols = data_size_.hor;
	float* dst = data_.data() + static_cast<size_t>(dst_row) * cols;
	if (src_row < 0)
	{
		ippsSet_32f(-120.f, dst, static_cast<int>(cols)); // floor before any data
		return;
	}
	const float* src = data_.data() + static_cast<size_t>(src_row) * cols;
	std::copy_n(src, cols, dst);
}

void WaterfallTile::ClearRow(int row)
{
	ippsSet_32f(-120.f, data_.data() + static_cast<size_t>(row) * data_size_.hor,
	            static_cast<int>(data_size_.hor));
}

void WaterfallTile::SetData(const draw_data& data)
{
	const auto& src = data.data;
	const auto& pf = data.freq_bounds;
	const size_t cols = data_size_.hor;
	const size_t rows = data_size_.vert;
	if (src.empty() || cols == 0 || rows == 0)
		return;

	// Which logical line does this block's timestamp belong to?
	const double line_time = duration_sec_ / static_cast<double>(rows);
	const int64_t line = line_time > 0. ? static_cast<int64_t>(std::floor(data.time_pos / line_time)) : 0;

	if (last_line_ < 0)
	{
		last_line_ = line;
		ClearRow(RowOfLine(line));
	}
	else if (line > last_line_)
	{
		// Seal the skipped lines: gaps repeat the last real line, the target line
		// is cleared so this block accumulates into it fresh.
		for (int64_t l = last_line_ + 1; l <= line; ++l)
		{
			const int r = RowOfLine(l);
			if (l < line) CopyRow(r, last_success_row_);
			else          ClearRow(r);
		}
		last_line_ = line;
	}
	else if (line < last_line_)
	{
		// Time went backwards (should not happen in a stream): ignore the advance.
		return;
	}

	const int row = RowOfLine(last_line_);

	// Project the incoming line onto the tile's frequency window and keep the
	// per-bin MAXIMUM (several blocks may land in the same line).
	const size_t c0 = FreqToCol(val_bounds_.hor, cols, std::max(pf.low,  val_bounds_.hor.low));
	const size_t c1 = FreqToCol(val_bounds_.hor, cols, std::min(pf.high, val_bounds_.hor.high));
	if (c1 >= c0)
	{
		float* rp = data_.data() + static_cast<size_t>(row) * cols;
		for (size_t c = c0; c <= c1 && c < cols; ++c)
		{
			const double f = val_bounds_.hor.low + (static_cast<double>(c) + 0.5) / cols * val_bounds_.hor.delta();
			const double frac = pf.delta() > 0. ? (f - pf.low) / pf.delta() : 0.;
			const size_t sidx = static_cast<size_t>(std::clamp(frac, 0.0, 1.0) * (src.size() - 1));
			rp[c] = std::max(rp[c], src[sidx]);
		}
	}

	row_filled_[row] = 1;
	last_success_row_ = row;
	is_data_updated_ = true;
}

void WaterfallTile::UpdateFromTile(const TileInterface* passed_data)
{
	const WaterfallTile* src = static_cast<const WaterfallTile*>(passed_data);
	if (!src)
		return;

	const size_t dcols = data_size_.hor;
	const size_t drows = data_size_.vert;
	if (dcols == 0 || drows == 0)
		return;

	if (src->val_bounds_.hor == val_bounds_.hor && src->data_size_.hor == dcols)
	{
		data_            = src->data_;
		row_filled_      = src->row_filled_;
		last_line_       = src->last_line_;
		last_success_row_= src->last_success_row_;
	}
	else
	{
		// Freq window changed: remap columns by frequency, keep rows 1:1.
		const size_t srows = std::min(drows, src->data_size_.vert);
		for (size_t r = 0; r < srows; ++r)
		{
			if (!src->row_filled_[r])
				continue;
			const float* srow = src->data_.data() + r * src->data_size_.hor;
			float* drow = data_.data() + r * dcols;
			for (size_t c = 0; c < dcols; ++c)
			{
				const double f = val_bounds_.hor.low + (static_cast<double>(c) + 0.5) / dcols * val_bounds_.hor.delta();
				const size_t sc = FreqToCol(src->val_bounds_.hor, src->data_size_.hor, f);
				drow[c] = srow[sc];
			}
			row_filled_[r] = 1;
		}
		last_line_       = src->last_line_;
		last_success_row_= src->last_success_row_;
	}
	is_data_updated_ = true;
}

argb_t WaterfallTile::GetNormColor(double density) const
{
	// Same normalisation as TileSPG: floor relative to the running average, scale
	// by the running maximum, then the shared HSV density palette.
	const double decrease = last_average_density_ * 0.79;
	const double delta = (max_density_ - decrease) * 0.9;
	if (delta <= 0.)
		return LUT_HSV_Instance::DensityToRGB(0.);
	return LUT_HSV_Instance::DensityToRGB((density - decrease) / delta);
}

void WaterfallTile::UpdateQimage(dynamic_qimage& dyn_qimage, const Limits<double>& power_bounds)
{
	const int cols = static_cast<int>(data_size_.hor);
	const int rows = static_cast<int>(data_size_.vert);
	const int W = static_cast<int>(dyn_qimage.size.hor);
	const int H = static_cast<int>(dyn_qimage.size.vert);
	if (cols == 0 || rows == 0 || W == 0 || H == 0 || last_line_ < 0)
		return;

	// Colour pivot from the filled history (mirrors TileSPG's density stats).
	double sum = 0.; int cnt = 0; float vmax = -1e30f;
	for (int r = 0; r < rows; ++r)
	{
		if (!row_filled_[r]) continue;
		const float* rp = data_.data() + static_cast<size_t>(r) * cols;
		for (int c = 0; c < cols; ++c)
		{
			if (rp[c] < -100.f) continue; // skip floor
			sum += rp[c]; ++cnt;
			if (rp[c] > vmax) vmax = rp[c];
		}
	}
	if (cnt > 0)
	{
		max_density_ = vmax;
		last_average_density_ = sum / cnt;
	}

	argb_t* out = dyn_qimage.data.data();
	for (int y = 0; y < H; ++y)
	{
		const int d = static_cast<int>(static_cast<double>(y) / H * rows); // 0..rows-1
		int64_t logical;
		if (newest_at_top_) logical = last_line_ - d;                 // top = newest
		else                logical = last_line_ - (rows - 1) + d;    // bottom = newest
		const int ring = RowOfLine(logical);

		const float* rp = data_.data() + static_cast<size_t>(ring) * cols;
		argb_t* line = out + static_cast<size_t>(y) * W;
		for (int x = 0; x < W; ++x)
		{
			const int sx = static_cast<int>(static_cast<double>(x) / W * cols);
			line[x] = GetNormColor(rp[sx]);
		}
	}
	is_data_updated_ = false;
}

void WaterfallTile::Reset()
{
	data_.assign(static_cast<size_t>(data_size_.hor) * data_size_.vert, -120.f);
	row_filled_.assign(data_size_.vert, 0);
	last_line_ = -1;
	last_success_row_ = -1;
	max_density_ = 0.f;
	last_average_density_ = 0.0;
}
