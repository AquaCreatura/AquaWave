#include "WaterfallTile.h"

#include "GUI/Tools/gui_conversions.h"

#include <ipps.h>

#include <algorithm>
#include <cmath>

using namespace aqua_gui;

WaterfallTile::WaterfallTile()
{
	// Frequency horizontal (zoomable), time vertical (rolling ring).
	tile_kind_  = TileKind::kWaterfall;
	is_rotated_ = false;
}

// Map a world frequency value to a column index in [0, cols-1].
static size_t FreqToCol(const Limits<double>& freq_range, size_t cols, double f)
{
	if (cols == 0) return 0;
	const long idx = static_cast<long>(std::floor(freq_range.pos(f) * cols));
	return static_cast<size_t>(std::clamp(idx, 0L, static_cast<long>(cols) - 1));
}

void WaterfallTile::CommitRelevantToRow(int row)
{
	const size_t cols = data_size_.hor;
	std::copy_n(relevant_line_.data(), cols, data_.data() + static_cast<size_t>(row) * cols);
	relevant_vec_[row] = true; // this ring row now holds data and is painted
}

void WaterfallTile::SetData(const draw_data& data)
{
	const auto& src = data.data;
	const auto& pf = data.freq_bounds;
	const size_t cols = data_size_.hor;
	const size_t rows = data_size_.vert;
	if (src.empty() || cols == 0 || rows == 0)
		return;

	// A line is pushed only when a block arrives after the current line has lived
	// longer than dx (the first block just starts the clock). duration is a
	// recommendation: with sparse data every block pushes one line, so the shown
	// span can exceed duration.
	const double dx_sec = duration_sec_ / static_cast<double>(rows);
	if (!row_timer_.isValid())
	{
		row_timer_.start();
	}
	else if (row_timer_.hasExpired(static_cast<int>(dx_sec * 1000.)))
	{
		CommitRelevantToRow(RowOfLine(last_line_)); // push the finished line
		++last_line_;
		// relevant_line_ is NOT reset: it carries into the next line as the base, so
		// regions the sweep has not revisited are simply duplicated. The block below
		// then updates it via per-bin MAX, so each line differs by its new data.
		relevant_vec_[RowOfLine(last_line_)] = false; // not painted until data arrives
		row_timer_.restart();
	}

	// Merge this block into the live line (per-bin MAXIMUM over the overlap of the
	// block's frequency coverage with this tile's window).
	const size_t c0 = FreqToCol(val_bounds_.hor, cols, std::max(pf.low,  val_bounds_.hor.low));
	const size_t c1 = FreqToCol(val_bounds_.hor, cols, std::min(pf.high, val_bounds_.hor.high));
	if (c1 >= c0)
	{
		for (size_t c = c0; c <= c1 && c < cols; ++c)
		{
			const double f = val_bounds_.hor.low + (static_cast<double>(c) + 0.5) / cols * val_bounds_.hor.delta();
			const size_t sidx = static_cast<size_t>(std::clamp(pf.pos(f), 0.0, 1.0) * (src.size() - 1));
			relevant_line_[c] = std::max(relevant_line_[c], src[sidx]);
		}
		relevant_vec_[RowOfLine(last_line_)] = true; // the live line has data now
	}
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

	last_line_     = src->last_line_;
	relevant_line_ = src->relevant_line_;
	relevant_vec_.assign(drows, false);

	// Same frequency window and column count: copy the ring and validity flags 1:1.
	if (src->val_bounds_.hor == val_bounds_.hor && src->data_size_.hor == dcols)
	{
		data_         = src->data_;
		relevant_vec_ = src->relevant_vec_;
	}
	else
	{
		// Frequency window changed: remap every ring row by frequency so the visible
		// history survives the zoom. Validity is a per-row (time) property.
		data_.assign(dcols * drows, -120.f);
		const size_t srows = std::min(drows, src->data_size_.vert);
		for (size_t r = 0; r < srows; ++r)
		{
			const float* srow = src->data_.data() + r * src->data_size_.hor;
			float* drow = data_.data() + r * dcols;
			for (size_t c = 0; c < dcols; ++c)
			{
				const double f = val_bounds_.hor.low + (static_cast<double>(c) + 0.5) / dcols * val_bounds_.hor.delta();
				drow[c] = srow[FreqToCol(src->val_bounds_.hor, src->data_size_.hor, f)];
			}
			relevant_vec_[r] = (r < src->relevant_vec_.size()) ? src->relevant_vec_[r] : false;
		}
		// Remap the live accumulator too, so the newest row is consistent.
		for (size_t c = 0; c < dcols; ++c)
		{
			const double f = val_bounds_.hor.low + (static_cast<double>(c) + 0.5) / dcols * val_bounds_.hor.delta();
			relevant_line_[c] = src->relevant_line_[FreqToCol(src->val_bounds_.hor, src->data_size_.hor, f)];
		}
	}
	is_data_updated_ = true;
}

void WaterfallTile::UpdateQimage(dynamic_qimage& dyn_qimage, const Limits<double>& power_bounds)
{
	const int cols = static_cast<int>(data_size_.hor);
	const int rows = static_cast<int>(data_size_.vert);
	const int out_w = static_cast<int>(dyn_qimage.size.hor);
	const int out_h = static_cast<int>(dyn_qimage.size.vert);
	if (cols == 0 || rows == 0 || out_w == 0 || out_h == 0)
		return;

	// The live line is `relevant_line_`; committed lines come from the ring. A ring
	// row that was never written is skipped (nullptr) and painted as the floor.
	auto row_ptr = [&](int64_t logical) -> const float*
	{
		if (logical == last_line_)
			return relevant_line_.data();
		if (logical < last_line_ && logical >= last_line_ - static_cast<int64_t>(rows) + 1)
		{
			const int r = RowOfLine(logical);
			if (r >= 0 && r < static_cast<int>(relevant_vec_.size()) && relevant_vec_[r])
				return data_.data() + static_cast<size_t>(r) * cols;
		}
		return nullptr;
	};

	// 1:1 map (frequency horizontal, time vertical) through the shared density->colour
	// curve, mirroring TileSPG's loop.
	float   max_density = 0.f;
	double  summ_density = 0.;
	int64_t density_counter = 0;
	argb_t* qimage_ptr = dyn_qimage.data.data();

	for (int out_y = 0; out_y < out_h; ++out_y)
	{
		const int d = std::clamp(out_y, 0, rows - 1);
		const int64_t logical = newest_at_top_ ? (last_line_ - d) : (last_line_ - (rows - 1) + d);
		const float* src_row = row_ptr(logical);

		for (int out_x = 0; out_x < out_w; ++out_x)
		{
			const int src_x = std::min(out_x * cols / out_w, cols - 1);
			const float density = src_row ? src_row[src_x] / 100. : -1.2f; // floor when unpainted

			*(qimage_ptr++) = NormDensityToColor(static_cast<double>(density));
			if (density > 0.)
			{
				max_density = std::max(max_density, density);
				summ_density += density;
				++density_counter;
			}
		}
	}

	if (density_counter == 0)
		return;
	const auto new_density = summ_density / density_counter;
	if (new_density != last_average_density_)
	{
		last_average_density_ = new_density;
		is_data_updated_ = true;
		max_density_ = std::max(max_density, max_density_);
	}
}

void WaterfallTile::Reset()
{
	// Pre-allocate the buffers (like TileSPG) so SetData needs no lazy seeding.
	data_.assign(data_size_.hor * data_size_.vert, -120.f);
	relevant_line_.assign(data_size_.hor, -120.f);
	relevant_vec_.assign(data_size_.vert, false);
	last_line_ = 0;
	row_timer_.invalidate();
	max_density_ = 0.f;
	last_average_density_ = 0.0;
}
