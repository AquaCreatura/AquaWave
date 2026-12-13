#pragma once
// WaterfallTile.h - a live, time-scrolling spectrogram tile for ChartTiler.
//
// Shares the ChartTiler infrastructure with TileSPG/TileDPX (zoom, bounds, image
// reuse). Frequency is horizontal (zoomable, kept in sync with the spectrum);
// time is vertical over a fixed rolling window that scrolls as new spectrum lines
// arrive.
//
// Time model (main prompt, point 5): the window (duration_sec_) is split into N
// rows, each lasting line_time_ = duration_sec_ / N. Every incoming block carries
// a real timestamp; it belongs to the row whose interval contains it.
//
// relevant_line model (main prompt, point 5.5) - the tile keeps ONE constantly
// updated accumulator `relevant_line_` (a full-band row of per-bin values):
//   * a new block only ever updates `relevant_line_`, taking the per-bin MAXIMUM
//     over the block's frequency coverage, so several blocks in one interval merge
//     and, in sweep mode, channels seen at different moments stack into one band;
//   * when the interval elapses, `relevant_line_` is committed (copied) into the
//     ring row for the closing interval and the accumulator is NOT cleared, so
//     bins that received no new data keep their last value and are carried into the
//     next row (vertical duplication, never an empty row);
//   * the ring buffer stores the committed history; rows wrap circularly, nothing
//     is shifted or reallocated;
//   * before the first valid block `relevant_line_` is uninitialised and no row is
//     committed, so no garbage is ever painted (the window shows the floor).
//
// Rendering reads the ring newest-first (or oldest-first, a toggle), bilinearly
// interpolates both axes for a smooth picture, and maps dB to colour through the
// shared HSV LUT with a robust, smoothed floor/peak window (good weak/strong
// signal contrast, no flicker).

#include "TileInterface.h"

#include <cstdint>
#include <vector>

class WaterfallTile : public TileInterface
{
public:
	WaterfallTile();

	// Total visible time depth (seconds) and the newest-line direction.
	void SetDuration(double seconds) { duration_sec_ = seconds > 0. ? seconds : 1.; }
	// true: newest row at the top (scrolls downward); false: newest at the bottom.
	void SetScrollDown(bool down) { newest_at_top_ = down; }

	void SetData(const draw_data& data) override;
	void UpdateFromTile(const TileInterface* passed_data) override;
	void UpdateQimage(dynamic_qimage& dyn_qimage, const Limits<double>& power_bounds) override;
	void Reset() override;

private:
	// Ring row index for a (possibly negative / wrapped) logical line number.
	int  RowOfLine(int64_t line) const { return static_cast<int>(((line % (int)data_size_.vert) + (int)data_size_.vert) % (int)data_size_.vert); }
	// Copy the live accumulator into a ring row.
	void CommitRelevantToRow(int row);
	// Paint a ring row with the noise floor.
	void ClearRow(int row);
	// Remap a source row onto this tile's frequency columns by frequency.
	void RemapRow(const float* src_row, size_t src_cols, const Limits<double>& src_freq, float* dst_row) const;

	std::vector<float> data_;           // committed ring: [time rows][freq cols]
	std::vector<float> relevant_line_;  // live accumulator: [freq cols] (the prompt's relevant_line)

	int64_t            last_line_{ -1 };  // logical line currently being accumulated
	int64_t            first_line_{ 0 };  // first logical line that ever held data
	bool               has_data_{ false };

	double             duration_sec_{ 10. };
	bool               newest_at_top_{ true };

	// Smoothed colour window (dB): a low percentile of the live band as the noise
	// floor and the strongest bin as the peak. EMA-smoothed so the palette is
	// stable frame to frame instead of flickering with every block.
	double             wf_floor_db_{ -90. };
	double             wf_peak_db_{ -20. };
	bool               wf_stats_init_{ false };
};
