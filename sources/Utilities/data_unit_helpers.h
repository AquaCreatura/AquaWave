#pragma once
// SweepManager.h - computes and walks the SDR-imitation scan pattern.
//
// When the file source runs as an SDR receiver it does not stream the whole band
// at once; it *sweeps* it: tune to a channel, capture one block, hop to the next
// channel, and so on. This class owns that pattern.
//
// Given the RF span [band_low, band_high] and the receiver rate, it lays out
// contiguous, centre-tuned channels across the span. The step between channels
// is NOT the channel bandwidth: the channel is filtered wider than the step so
// that the seam between neighbouring blocks falls inside the flat part of the
// channel response (see ResamplerManager::UsableHalfBandwidthHz). With a step
// equal to the bandwidth the seam sits exactly on the -6 dB edge and the sweep
// shows a dip every step.
//
// e.g. 930..960 MHz, sdr_sr = 1 MHz, bw_ratio = 0.9 -> channel 0.9 MHz, step
// 0.7 MHz -> centres 930.35, 931.05, 931.75 ...
// GetNext() returns the next centre and wraps, so the sweep repeats.
//
// The manager is pure data/logic: no threads, no Qt. The reader drives it.
// It is only ever used while SDR-imitation is on; the plain file path never
// touches it.

#include <cstdint>
#include <map>
#include <set>
#include <vector>
#include "aqua_defines.h"
using namespace aqua;
namespace signal_source
{
    class SweepManager
    {
    public:
        // Rebuild the pattern for a new span / usable half-band. half_usable_hz is
        // the flat half of the channel response (DC..roll-off start): the first
        // and last channels are pulled in by exactly that half-band, and the step
        // between the rest is slightly less than twice it, so the seam between
        // neighbouring blocks always lands inside the flat part. Safe to call on
        // every Initiate so the user can change the range and the sweep
        // re-initialises.
        void ReInit(int64_t band_low_hz, int64_t band_high_hz, double half_usable_hz);

        // Next channel centre (Hz), advancing the cursor and wrapping.
        // Returns 0 when the pattern is empty.
        int64_t GetNext();

        // Current channel centre without advancing (0 if empty).
        int64_t Current() const;

        bool   Empty() const { return pattern_.empty(); }
        size_t Size() const  { return pattern_.size(); }
        // Actual distance between neighbouring centres (Hz).
        int64_t ChannelStepHz() const;

        const std::vector<int64_t>& Pattern() const { return pattern_; }

    private:
        std::vector<int64_t> pattern_;   // channel centres, Hz
        size_t               index_{ 0 };
    };

	// Per-carrier bookkeeping shared by the DPX and waterfall tiles.
	//
	// A sweeping receiver delivers blocks on different carriers, and neighbouring
	// blocks overlap (the captured block is wider than the step between tune
	// points), so drawing every block over its whole span paints the overlap
	// twice and smears the rolled-off channel edges over each other. This holder
	// keeps the frequency footprint of every carrier and hands out a per-carrier
	// LANE: the block's own span clipped to the half-way points towards the
	// nearest lower / higher carrier. For equal-rate channels the lanes of a
	// sweep tile the band exactly - no gaps, no overlaps - so every frequency
	// bin is painted by one block only.
	//
	// The lane depends on the neighbours in FREQUENCY, not on the arrival order,
	// so the sweep wrapping around (last channel -> first) needs no special case.
	class DataUnitMetaHolder
	{
	public:
		// Register/refresh a carrier footprint (Hz). Persists until Clear() so the
		// lanes survive the waterfall's per-line resets; the call also marks the
		// carrier as visited in the current line.
		void SetUnit(const freq_params& freq);
		// Has this carrier already contributed to the current line?
		bool CheckIsContain(int64_t carrier_hz) const;
		// New waterfall line: forget the visits, keep the frequency partition.
		void NextLine();
		// Full reset (new span, new tile).
		void Clear();

		struct MetaHolder {
			freq_params		freq;
			Limits<double>	lane_hz{ 0., 0. };	// allowed draw window, Hz
		};
		// Дополнительно: получение данных по частоте, если нужно
		const MetaHolder* GetMetaByCarrier(int64_t carrier_hz) const;

		// The carrier's lane expressed in the units of `block_bounds` (the block's
		// own freq_bounds, which spans exactly the unit's samplerate - the charts
		// divide it for display only). Unknown or rate-less units fall back to the
		// whole block, i.e. no trimming.
		Limits<double> GetLaneInUnits(int64_t carrier_hz, const Limits<double>& block_bounds) const;

	private:
		// Re-derive every lane after the set of carriers changed.
		void UpdateLanes();

		// Ключом карты сделаем carrier_hz для быстрого поиска по частоте; порядок
		// ключей даёт соседей по частоте как соседей в карте.
		std::map<int64_t, MetaHolder> units_;
		std::set<int64_t>             seen_;	// carriers drawn into the current line
	};

}