#include "data_unit_helpers.h"

#include <algorithm>
#include <cmath>

namespace signal_source
{
	void SweepManager::ReInit(int64_t band_low_hz, int64_t band_high_hz, double bandwidth)
	{
		pattern_.clear();
		index_ = 0;
		channel_bw_hz_ = 0;

		if (band_high_hz <= band_low_hz)
			return;

		// Channel bandwidth = receiver rate scaled by the usable-bandwidth ratio.
		double bw = bandwidth;
		channel_bw_hz_ = static_cast<int64_t>(std::llround(bw));

		// Lay out contiguous centre-tuned channels across the span with FULL
		// coverage. The channel count is the ceiling of span/bw, so the last
		// channel may overlap the previous one or hang slightly off the top edge -
		// both are allowed; the requirement is that no frequency is left uncovered.
		const int64_t span = band_high_hz - band_low_hz;
		const int count = static_cast<int>((span + channel_bw_hz_ - 1) / channel_bw_hz_); // ceil
		if (count > 0)
		{
			for (int i = 0; i < count; ++i)
			{
				int64_t centre = static_cast<int64_t>(band_low_hz + bw * (i + 0.5));
				if (i == (count - 1))
					centre = band_high_hz - bw / 2;
				pattern_.push_back(centre);
			}
		}

		// Degenerate span (narrower than one channel): a single centre.
		if (pattern_.empty())
			pattern_.push_back((band_low_hz + band_high_hz) / 2);
	}

	int64_t SweepManager::GetNext()
	{
		if (pattern_.empty())
			return 0;
		const int64_t centre = pattern_[index_];
		index_ = (index_ + 1) % pattern_.size();
		return centre;
	}

	int64_t SweepManager::Current() const
	{
		return pattern_.empty() ? 0 : pattern_[index_];
	}

	void DataUnitMetaHolder::SetUnit(DataInfo& unit)
	{
		// Keyed by carrier_hz; re-recording the same carrier refreshes its metadata.
		units_[unit.freq_info_.carrier_hz].freq = unit.freq_info_;
	}

	bool DataUnitMetaHolder::CheckIsContain(int64_t carrier_hz)
	{
		return (GetMetaByCarrier(carrier_hz) != nullptr);
	}

	void DataUnitMetaHolder::Clear()
	{
		units_.clear();
	}

	const DataUnitMetaHolder::MetaHolder* DataUnitMetaHolder::GetMetaByCarrier(int64_t carrier_hz) const
	{
		auto it = units_.find(carrier_hz);
		if (it != units_.end())
			return &(it->second);
		return nullptr;
	}
}
