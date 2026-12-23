#pragma once
// WaterfallTile.h - a live, time-scrolling spectrogram tile for ChartTiler.
//
// Frequency is horizontal (zoomable, kept in sync with the spectrum, no rotation);
// time is vertical over a rolling ring of N rows. The idea is deliberately simple:
//
// Push model driven by the sweep, not by wall-clock time: a block updates
// meta_holder and merges into the live line `relevant_line_` over its carrier's
// lane. A line is pushed when a block arrives whose carrier already contributed
// to the current line - that means the sweep has wrapped around, the round is
// complete. Then the line is committed into the ring and a new line starts.
//   * if a single block flies (same carrier), every block pushes a line;
//   * with a sweep, one line per full sweep round;
//   * `relevant_line_` is NOT reset - it carries into the next line as the base,
//     so regions the sweep has not revisited yet are duplicated (that is intended);
//   * if data stops, the waterfall freezes (it never scrolls on wall-clock time);
//   * a ring row that was never written (data had not reached it yet) is NOT painted
//     (relevant_vec_) - the not-yet-filled part of the window stays empty.
//
// Rendering is a straight 1:1 map of the ring (newest-first or oldest-first, a
// toggle) through the explicit dB normalization range (power_bounds), mirroring TileSPG.

#include "TileInterface.h"
#include "Utilities/data_unit_helpers.h"

#include <cstdint>
#include <vector>

class WaterfallTile : public TileInterface
{
public:
	WaterfallTile();

	// true: newest row at the top (scrolls downward); false: newest at the bottom.
	void SetScrollDown(bool down) { newest_at_top_ = down; }

	void SetData(const draw_data& data) override;
	void UpdateFromTile(const TileInterface* passed_data) override;
	void UpdateQimage(dynamic_qimage& dyn_qimage, const Limits<double>& power_bounds) override;
	void Reset() override;

private:
	// Ring row index for a (possibly negative / wrapped) logical line number.
	int RowOfLine(int64_t line) const { return static_cast<int>(((line % (int)data_size_.vert) + (int)data_size_.vert) % (int)data_size_.vert); }
	// Commit the live accumulator into a ring row (and mark that row as painted).
	void CommitRelevantToRow(int row);

	// Merge one carrier block into the live line over its lane fragment.
	void MergeBlock(const draw_data& data, const std::vector<float>& bins);

	std::vector<float> data_;           // committed ring: [time rows][freq cols]
	std::vector<float> relevant_line_;  // live line being built: [freq cols]

	// Tracks which carriers have already contributed to the CURRENT live line.
	// Cleared whenever the line advances; a repeat means the sweep wrapped around
	// (the round is complete) and pushes the line. It also owns the per-carrier
	// frequency partition (lane), which is derived from the neighbouring carriers
	// and therefore survives the line advance.
	signal_source::DataUnitMetaHolder meta_holder_;

	int64_t          last_line_{ 0 };   // logical index of the newest (live) line
	bool             newest_at_top_{ true };
};
