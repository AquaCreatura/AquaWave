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

void WaterfallTile::CommitRelevantToRow(int row)
{
	if (!has_data_)
		return; // never copy an uninitialised accumulator into history (prompt 5.5)
	const size_t cols = data_size_.hor;
	std::copy_n(relevant_line_.data(), cols, data_.data() + static_cast<size_t>(row) * cols);
}

void WaterfallTile::ClearRow(int row)
{
	ippsSet_32f(-120.f, data_.data() + static_cast<size_t>(row) * data_size_.hor,
	            static_cast<int>(data_size_.hor));
}

// Remap one source row (in src's frequency window) onto this tile's columns.
void WaterfallTile::RemapRow(const float* src_row, size_t src_cols, const Limits<double>& src_freq, float* dst_row) const
{
	const size_t cols = data_size_.hor;
	for (size_t c = 0; c < cols; ++c)
	{
		const double f = val_bounds_.hor.low + (static_cast<double>(c) + 0.5) / cols * val_bounds_.hor.delta();
		const size_t sc = FreqToCol(src_freq, src_cols, f);
		dst_row[c] = src_row[sc];
	}
}

void WaterfallTile::SetData(const draw_data& data)
{
	const auto& src = data.data;
	const auto& pf = data.freq_bounds;
	const size_t cols = data_size_.hor;
	const size_t rows = data_size_.vert;
	if (src.empty() || cols == 0 || rows == 0)
		return;

	// Which logical row does this block's (real) timestamp belong to?
	const double line_time = duration_sec_ / static_cast<double>(rows);
	const int64_t line = line_time > 0. ? static_cast<int64_t>(std::floor(data.time_pos / line_time)) : 0;

	if (!has_data_)
	{
		// First valid block: seed the accumulator with the floor, never paint yet.
		relevant_line_.assign(cols, -120.f);
		data_.assign(cols * rows, -120.f);
		last_line_  = line;
		first_line_ = line;
		has_data_   = true;
	}
	else if (line > last_line_)
	{
		// Intervals [last_line_, line) have elapsed: commit the live accumulator
		// into each one. Because relevant_line_ is not cleared, skipped intervals
		// repeat the same band (vertical duplication) instead of leaving holes.
		const int64_t steps = line - last_line_;
		if (steps >= static_cast<int64_t>(rows))
		{
			for (int r = 0; r < static_cast<int>(rows); ++r)
				CommitRelevantToRow(r);
		}
		else
		{
			for (int64_t l = last_line_; l < line; ++l)
				CommitRelevantToRow(RowOfLine(l));
		}
		last_line_ = line;
	}
	else if (line < last_line_)
	{
		// Time went backwards (should not happen in a stream): ignore the advance.
		return;
	}

	// Accumulate this block into relevant_line_ ONLY (prompt 5.5): project onto
	// this tile's frequency window and keep the per-bin maximum.
	const size_t c0 = FreqToCol(val_bounds_.hor, cols, std::max(pf.low,  val_bounds_.hor.low));
	const size_t c1 = FreqToCol(val_bounds_.hor, cols, std::min(pf.high, val_bounds_.hor.high));
	if (c1 >= c0)
	{
		for (size_t c = c0; c <= c1 && c < cols; ++c)
		{
			const double f = val_bounds_.hor.low + (static_cast<double>(c) + 0.5) / cols * val_bounds_.hor.delta();
			const double frac = pf.delta() > 0. ? (f - pf.low) / pf.delta() : 0.;
			const size_t sidx = static_cast<size_t>(std::clamp(frac, 0.0, 1.0) * (src.size() - 1));
			relevant_line_[c] = std::max(relevant_line_[c], src[sidx]);
		}
	}
	is_data_updated_ = true;
}

void WaterfallTile::UpdateFromTile(const TileInterface* passed_data)
{
	const WaterfallTile* src = static_cast<const WaterfallTile*>(passed_data);
	if (!src || !src->has_data_)
		return;

	const size_t dcols = data_size_.hor;
	const size_t drows = data_size_.vert;
	if (dcols == 0 || drows == 0)
		return;

	has_data_   = true;
	last_line_  = src->last_line_;
	first_line_ = src->first_line_;

	// Same frequency window and column count: copy the ring and accumulator 1:1.
	if (src->val_bounds_.hor == val_bounds_.hor && src->data_size_.hor == dcols)
	{
		data_           = src->data_;
		relevant_line_  = src->relevant_line_;
	}
	else
	{
		// Frequency window changed: remap every ring row and the accumulator by
		// frequency so the visible history and the live line survive the zoom.
		data_.assign(dcols * drows, -120.f);
		relevant_line_.assign(dcols, -120.f);
		const size_t srows = std::min(drows, src->data_size_.vert);
		for (size_t r = 0; r < srows; ++r)
		{
			const float* srow = src->data_.data() + r * src->data_size_.hor;
			float* drow = data_.data() + r * dcols;
			RemapRow(srow, src->data_size_.hor, src->val_bounds_.hor, drow);
		}
		RemapRow(src->relevant_line_.data(), src->data_size_.hor, src->val_bounds_.hor, relevant_line_.data());
	}
	is_data_updated_ = true;
}

void WaterfallTile::UpdateQimage(dynamic_qimage& dyn_qimage, const Limits<double>& power_bounds)
{
	const int cols = static_cast<int>(data_size_.hor);
	const int rows = static_cast<int>(data_size_.vert);
	const int W = static_cast<int>(dyn_qimage.size.hor);
	const int H = static_cast<int>(dyn_qimage.size.vert);
	if (cols == 0 || rows == 0 || W == 0 || H == 0 || !has_data_)
		return;

	// --- Robust, smoothed colour window from the live full-band accumulator ---
	// A low percentile of the real bins estimates the noise floor; the strongest
	// bin is the peak. EMA smoothing keeps the palette stable between frames so
	// the picture does not flicker as the sweep visits different channels.
	{
		std::vector<float> vals;
		vals.reserve(cols);
		float vmax = -1e30f;
		for (int c = 0; c < cols; ++c)
		{
			const float v = relevant_line_[c];
			if (v > -100.f) { vals.push_back(v); if (v > vmax) vmax = v; }
		}
		if (!vals.empty())
		{
			const size_t p = static_cast<size_t>(vals.size() * 0.15); // ~noise floor
			std::nth_element(vals.begin(), vals.begin() + p, vals.end());
			const double new_floor = vals[p];
			const double new_peak = std::max<double>(vmax, new_floor + 6.0);
			if (!wf_stats_init_)
			{
				wf_floor_db_ = new_floor; wf_peak_db_ = new_peak; wf_stats_init_ = true;
			}
			else
			{
				wf_floor_db_ = 0.85 * wf_floor_db_ + 0.15 * new_floor;
				wf_peak_db_  = 0.70 * wf_peak_db_  + 0.30 * new_peak;
			}
			if (wf_peak_db_ < wf_floor_db_ + 6.0)
				wf_peak_db_ = wf_floor_db_ + 6.0;
		}
	}
	const double floor_db = wf_floor_db_;
	const double span_db = std::max(1e-3, wf_peak_db_ - wf_floor_db_);

	// Per-frame palette: quantise the normalised density to 256 levels and look
	// up the shared HSV LUT once per level (gamma lifts weak signals; a small
	// offset keeps the noise floor a solid dark colour, not a transparent hole).
	argb_t frame_pal[256];
	for (int i = 0; i < 256; ++i)
	{
		const double t = static_cast<double>(i) / 255.0;
		const double shaped = 0.02 + 0.98 * std::pow(t, 0.75);
		frame_pal[i] = LUT_HSV_Instance::DensityToRGB(shaped);
	}

	// --- Bilinear render (smooth in both frequency and time) ---
	auto row_ptr = [&](int64_t logical) -> const float*
	{
		if (logical == last_line_)     return relevant_line_.data();
		if (logical >= first_line_)    return data_.data() + static_cast<size_t>(RowOfLine(logical)) * cols;
		return nullptr; // before the stream started
	};
	auto sample = [&](const float* rp, double fx) -> float
	{
		if (!rp) return -120.f;
		int c0 = std::clamp(static_cast<int>(std::floor(fx)), 0, cols - 1);
		const int c1 = std::min(c0 + 1, cols - 1);
		const double fr = fx - c0;
		return static_cast<float>((1.0 - fr) * rp[c0] + fr * rp[c1]);
	};

	const double col_scale = static_cast<double>(cols) / W;
	const double row_scale = static_cast<double>(rows) / H;
	argb_t* out = dyn_qimage.data.data();
	for (int y = 0; y < H; ++y)
	{
		double fy = std::clamp((y + 0.5) * row_scale - 0.5, 0.0, static_cast<double>(rows - 1));
		const int d0 = static_cast<int>(std::floor(fy));
		const int d1 = std::min(d0 + 1, rows - 1);
		const double fr_y = fy - d0;
		int64_t log0, log1;
		if (newest_at_top_) { log0 = last_line_ - d0; log1 = last_line_ - d1; }
		else                { log0 = last_line_ - (rows - 1) + d0; log1 = last_line_ - (rows - 1) + d1; }
		const float* r0 = row_ptr(log0);
		const float* r1 = row_ptr(log1);

		argb_t* line = out + static_cast<size_t>(y) * W;
		for (int x = 0; x < W; ++x)
		{
			const double fx = std::clamp((x + 0.5) * col_scale - 0.5, 0.0, static_cast<double>(cols - 1));
			const float v0 = sample(r0, fx);
			const float v1 = sample(r1, fx);
			const double db = (1.0 - fr_y) * v0 + fr_y * v1;
			const double t = std::clamp((db - floor_db) / span_db, 0.0, 1.0);
			line[x] = frame_pal[static_cast<int>(t * 255.0)];
		}
	}
	is_data_updated_ = false;
}

void WaterfallTile::Reset()
{
	data_.clear();
	relevant_line_.clear();
	last_line_  = -1;
	first_line_ = 0;
	has_data_   = false;
	max_density_ = 0.f;
	last_average_density_ = 0.0;
	wf_stats_init_ = false;
}
