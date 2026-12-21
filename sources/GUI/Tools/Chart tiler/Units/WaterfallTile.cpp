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

void WaterfallTile::CommitRelevantToRow(int row)
{
	const size_t cols = data_size_.hor;
	std::copy_n(relevant_line_.data(), cols, data_.data() + static_cast<size_t>(row) * cols);
	relevant_vec_[row] = true; // this ring row now holds data and is painted
}

void WaterfallTile::SetData(const draw_data& data)
{
	const auto& bins = data.data;
	if (bins.empty() || data_size_.hor == 0 || data_size_.vert == 0)
		return;

	AdvanceRowIfNeeded();
	MergeBlock(data, bins);

	is_data_updated_ = true;
}

// A line is pushed only when a block arrives after the current line has lived
// longer than dx (the first block just starts the clock). duration is a
// recommendation: with sparse data every block pushes one line, so the shown span
// can exceed duration.
void WaterfallTile::AdvanceRowIfNeeded()
{
	if (!row_timer_.isValid())
	{
		row_timer_.start();
		return;
	}

	const double dx_sec = duration_sec_ / static_cast<double>(data_size_.vert);
	if (!row_timer_.hasExpired(static_cast<int>(dx_sec * 1000.)))
		return;

	CommitRelevantToRow(RowOfLine(last_line_)); // push the finished line
	++last_line_;

	// New live line: forget which carriers contributed to the previous one, so each
	// carrier overwrites its fragment once, then merges by max on repeats. The
	// frequency partition itself is kept - it does not depend on time.
	meta_holder_.NextLine();

	// relevant_line_ is NOT reset: it carries into the next line as the base, so
	// regions the sweep has not revisited are duplicated. MergeBlock then updates it
	// (overwrite on first visit, per-bin MAX on repeats), so each line differs.
	relevant_vec_[RowOfLine(last_line_)] = false; // not painted until data arrives
	row_timer_.restart();
}

// Merge one carrier block into the live line.
void WaterfallTile::MergeBlock(const draw_data& data, const std::vector<float>& bins)
{
	const Limits<double>& win  = val_bounds_.hor;   // tile frequency window
	const Limits<double>& span = data.freq_bounds;   // block frequency coverage
	const size_t cols = data_size_.hor;

	// Register the carrier first: the holder keeps the frequency partition across
	// lines, so its lane is known before painting.
	aqua::freq_params unit;
	unit.carrier_hz    = data.carrier_hz;
	unit.samplerate_hz = data.samplerate_hz;
	const bool first_visit = !meta_holder_.CheckIsContain(data.carrier_hz);
	meta_holder_.SetUnit(unit);

	// Paint only this carrier's lane (its block minus the overlap with its
	// neighbours), so adjacent sweep blocks do not overdraw each other.
	const Limits<double> lane = meta_holder_.GetLaneInUnits(data.carrier_hz, span);

	// Columns spanned by the block ∩ lane ∩ tile window (Limits::pos -> column index).
	const size_t c0 = std::clamp(static_cast<long>(std::floor(win.pos(std::max({ span.low, lane.low, win.low }))  * cols)), 0L, static_cast<long>(cols) - 1);
	const size_t c1 = std::clamp(static_cast<long>(std::floor(win.pos(std::min({ span.high, lane.high, win.high })) * cols)), 0L, static_cast<long>(cols) - 1);
	if (c1 < c0)
		return;

	// First visit of this carrier this line overwrites its fragment; repeats merge by max.
	for (size_t c = c0; c <= c1 && c < cols; ++c)
	{
		const double freq = win.lerp((static_cast<double>(c) + 0.5) / cols); // column centre frequency
		const size_t bin  = static_cast<size_t>(std::clamp(span.pos(freq), 0.0, 1.0) * (bins.size() - 1));
		relevant_line_[c] = first_visit ? bins[bin] : std::max(relevant_line_[c], bins[bin]);
	}

	relevant_vec_[RowOfLine(last_line_)] = true; // the live line has data now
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
	meta_holder_   = src->meta_holder_; // частотное разбиение не зависит от масштаба
	relevant_vec_.assign(drows, false);

	// Same frequency window and column count: copy the ring and validity flags 1:1.
	if (src->val_bounds_.hor == val_bounds_.hor && src->data_size_.hor == dcols)
	{
		data_         = src->data_;
		relevant_vec_ = src->relevant_vec_;
		is_data_updated_ = true;
		return;
	}

	// Frequency window changed: remap every ring row (and the live line) by
	// frequency so the visible history survives the zoom. Validity is per-row (time).
	data_.assign(dcols * drows, -120.f);
	const size_t srows = std::min(drows, src->data_size_.vert);
	for (size_t r = 0; r < srows; ++r)
	{
		const float* srow = src->data_.data() + r * src->data_size_.hor;
		float* drow = data_.data() + r * dcols;
		for (size_t c = 0; c < dcols; ++c)
		{
			const double freq = val_bounds_.hor.lerp((static_cast<double>(c) + 0.5) / dcols);
			const long idx = static_cast<long>(std::floor(src->val_bounds_.hor.pos(freq) * src->data_size_.hor));
			drow[c] = srow[std::clamp(idx, 0L, static_cast<long>(src->data_size_.hor) - 1)];
		}
		relevant_vec_[r] = (r < src->relevant_vec_.size()) ? src->relevant_vec_[r] : false;
	}

	for (size_t c = 0; c < dcols; ++c)
	{
		const double freq = val_bounds_.hor.lerp((static_cast<double>(c) + 0.5) / dcols);
		const long idx = static_cast<long>(std::floor(src->val_bounds_.hor.pos(freq) * src->data_size_.hor));
		relevant_line_[c] = src->relevant_line_[std::clamp(idx, 0L, static_cast<long>(src->data_size_.hor) - 1)];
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
	meta_holder_.Clear();
	last_line_ = 0;
	row_timer_.invalidate();
	max_density_ = 0.f;
	last_average_density_ = 0.0;
}
