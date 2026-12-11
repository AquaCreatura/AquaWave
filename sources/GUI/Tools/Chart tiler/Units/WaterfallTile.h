#pragma once
// WaterfallTile.h - a live, time-scrolling spectrogram tile for ChartTiler.
//
// Shares the ChartTiler infrastructure with TileSPG/TileDPX (zoom, bounds, image
// reuse). Frequency is horizontal (zoomable, kept in sync with the spectrum),
// time is vertical over a fixed window that scrolls as new spectrum lines arrive.
//
// Time model (per the main prompt, point 3): the window (duration_sec_) is split
// into N lines, each lasting line_time_ = duration_sec_ / N. Every incoming block
// carries a timestamp; it belongs to the line whose interval contains it.
//   * several blocks in the same line -> the line keeps the per-bin MAXIMUM;
//   * when a block arrives for a later line, the skipped lines are filled with a
//     copy of the last real line (so empty time still paints, vertically);
//   * lines wrap circularly, nothing is shifted or reallocated.
// Rendering reads the ring newest-first (or oldest-first, a toggle) and maps
// density to colour exactly like TileSPG (average/max normalisation + HSV LUT).

#include "TileInterface.h"

class WaterfallTile : public TileInterface
{
public:
	WaterfallTile();

	// Total visible time depth (seconds) and the newest-line direction.
	void SetDuration(double seconds) { duration_sec_ = seconds > 0. ? seconds : 1.; }
	// true: newest line at the top (scrolls downward); false: newest at bottom.
	void SetScrollDown(bool down) { newest_at_top_ = down; }

	void SetData(const draw_data& data) override;
	void UpdateFromTile(const TileInterface* passed_data) override;
	void UpdateQimage(dynamic_qimage& dyn_qimage, const Limits<double>& power_bounds) override;
	void Reset() override;

protected:
	argb_t GetNormColor(double density) const;

private:
	int  RowOfLine(int64_t line) const { return static_cast<int>(((line % (int)data_size_.vert) + (int)data_size_.vert) % (int)data_size_.vert); }
	void CopyRow(int dst_row, int src_row);
	void ClearRow(int row);

	std::vector<float> data_;        // [time rows][freq cols]
	std::vector<char>  row_filled_;  // per ring row: has real data
	int64_t            last_line_{ -1 };
	int                last_success_row_{ -1 };

	double             duration_sec_{ 10. };
	bool               newest_at_top_{ true };
};
