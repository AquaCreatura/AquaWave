#pragma once
// WaterfallTile.h - a live, time-scrolling spectrogram tile for ChartTiler.
//
// Frequency is horizontal (zoomable, kept in sync with the spectrum, no rotation);
// time is vertical over a rolling ring of N rows. The idea is deliberately simple:
//
// Push model: a QElapsedTimer measures how long the current line has been alive.
// Incoming blocks merge into the live line `relevant_line_` (per-bin MAXIMUM over the
// block's coverage). When a block arrives AFTER the line has lived longer than
// dx = duration_sec_ / N, we push: commit the line into the ring, advance the line and
// restart the timer. `relevant_line_` is NOT reset - it carries into the next line as
// the base, so regions the sweep has not revisited are duplicated (that is intended).
// So:
//   * a line is only ever pushed by a real block - if data stops, the waterfall
//     freezes (it never scrolls on wall-clock time alone);
//   * each line differs from the previous by the new data merged into it;
//   * duration_sec_ is only a RECOMMENDATION (it sets dx, the minimum line age). If
//     data is sparse, one block still pushes one line and the shown span can exceed
//     duration - that is fine;
//   * a ring row that was never written (data had not reached it yet) is NOT painted
//     (relevant_vec_) - the not-yet-filled part of the window stays empty.
//
// Rendering is a straight 1:1 map of the ring (newest-first or oldest-first, a
// toggle) through the shared density->colour curve, mirroring TileSPG.

#include "TileInterface.h"
#include "Utilities/data_unit_helpers.h"

#include <qelapsedtimer.h>

#include <cstdint>
#include <vector>

class WaterfallTile : public TileInterface
{
public:
	WaterfallTile();

	// Total visible time depth (seconds) - only sets dx; and the scroll direction.
	void SetDuration(double seconds) { duration_sec_ = seconds > 0. ? seconds : 1.; }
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

	// Push the finished live line into the ring when it has lived longer than one
	// row's time step (dx), advance the line and reset the per-line carrier tracker.
	void AdvanceRowIfNeeded();
	// Merge one carrier block into the live line: overwrite its frequency fragment
	// on the first visit this line, merge by per-bin maximum on repeat visits.
	void MergeBlock(const draw_data& data, const std::vector<float>& bins);

	std::vector<float> data_;           // committed ring: [time rows][freq cols]
	std::vector<float> relevant_line_;  // live line being built: [freq cols]

	// Tracks which carriers have already contributed to the CURRENT live line.
	// Cleared whenever the line advances. A carrier seen for the first time this
	// line overwrites its frequency fragment; a carrier seen again merges by
	// per-bin maximum (so a fresh measurement replaces stale carried-over data,
	// while genuine repeats within one line accumulate the strongest bins).
	// It also owns the per-carrier frequency partition (lane), which is derived
	// from the neighbouring carriers and therefore survives the line advance.
	signal_source::DataUnitMetaHolder meta_holder_;

	int64_t          last_line_{ 0 };   // logical index of the newest (live) line
	QElapsedTimer    row_timer_;        // age of the current line (started on first block, restarted on push)

	double           duration_sec_{ 10. };
	bool             newest_at_top_{ true };
};
