#pragma once
// SweepManager.h - computes and walks the SDR-imitation scan pattern.
//
// When the file source runs as an SDR receiver it does not stream the whole band
// at once; it *sweeps* it: tune to a channel, capture one block, hop to the next
// channel, and so on. This class owns that pattern.
//
// Given the RF span [band_low, band_high] and the receiver rate, it derives the
// channel bandwidth (sdr_bw = sdr_sr * bw_ratio) and lays out contiguous,
// centre-tuned channels across the span, e.g. for 930..960 MHz with sdr_sr = 1 MHz
// and bw_ratio = 0.9 -> sdr_bw = 0.9 MHz -> centres 930.45, 931.35, 932.25 ...
// GetNext() returns the next centre and wraps, so the sweep repeats.
//
// The manager is pure data/logic: no threads, no Qt. The reader drives it.
// It is only ever used while SDR-imitation is on; the plain file path never
// touches it.

#include <cstdint>
#include <map>
#include <vector>
#include "Interfaces/ark_defs.h"
using namespace aqua;
namespace signal_source
{
    class SweepManager
    {
    public:
        // Rebuild the pattern for a new span / rate. Safe to call on every
        // Initiate so the user can change the range and the sweep re-initialises.
        void ReInit(int64_t band_low_hz, int64_t band_high_hz, double bw_ratio);

        // Next channel centre (Hz), advancing the cursor and wrapping.
        // Returns 0 when the pattern is empty.
        int64_t GetNext();

        // Current channel centre without advancing (0 if empty).
        int64_t Current() const;

        bool   Empty() const { return pattern_.empty(); }
        size_t Size() const  { return pattern_.size(); }
        int64_t ChannelBandwidthHz() const { return channel_bw_hz_; }
        const std::vector<int64_t>& Pattern() const { return pattern_; }

    private:
        std::vector<int64_t> pattern_;   // channel centres, Hz
        size_t               index_{ 0 };
        int64_t              channel_bw_hz_{ 0 };
    };

	class DataUnitMetaHolder
	{
	public:
		void SetUnit(DataInfo& unit);
		bool CheckIsContain(int64_t carrier_hz);
		void Clear();


		struct MetaHolder {
			freq_params freq;
		};
		// Дополнительно: получение данных по частоте, если нужно
		const MetaHolder* GetMetaByCarrier(int64_t carrier_hz) const;


	private:
		// Ключом карты сделаем carrier_hz для быстрого поиска по частоте
		std::map<int64_t, MetaHolder> units_;
	};

}
