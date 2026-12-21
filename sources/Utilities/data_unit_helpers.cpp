#include "data_unit_helpers.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace signal_source
{
	void SweepManager::ReInit(int64_t band_low_hz, int64_t band_high_hz, double half_usable_hz)
	{
		pattern_.clear();
		index_ = 0;

		if (band_high_hz <= band_low_hz || half_usable_hz <= 0.)
			return;

		const double span = double(band_high_hz - band_low_hz);
		// Крайние каналы сдвинуты внутрь на ровную половину полосы: их АЧХ
		// дотягивает до самого края диапазона без спада.
		const double half = (std::min)(half_usable_hz, span / 2.);
		const double inner_span = span - 2. * half;
		// Шаг чуть меньше двух ровных половин: стык соседей остаётся внутри
		// ровной части АЧХ, перекрытие небольшое.
		const double max_step = 2. * half * 0.95;

		int count = 1;
		if (inner_span > 1.)
			count = static_cast<int>(std::ceil(inner_span / max_step)) + 1;
		if (count < 1)
			count = 1;

		const double spacing = (count > 1) ? inner_span / (count - 1) : 0.;
		for (int i = 0; i < count; ++i)
			pattern_.push_back(static_cast<int64_t>(std::llround(band_low_hz + half + spacing * i)));

		// Degenerate span (narrower than one channel): a single centre.
		if (pattern_.empty())
			pattern_.push_back((band_low_hz + band_high_hz) / 2);
	}

	int64_t SweepManager::ChannelStepHz() const
	{
		if (pattern_.size() < 2)
			return 0;
		return pattern_[1] - pattern_[0];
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

	void DataUnitMetaHolder::SetUnit(const freq_params& freq)
	{
		// Keyed by carrier_hz; re-recording the same carrier refreshes its metadata.
		units_[freq.carrier_hz].freq = freq;
		seen_.insert(freq.carrier_hz);
		UpdateLanes();
	}

	bool DataUnitMetaHolder::CheckIsContain(int64_t carrier_hz) const
	{
		return seen_.count(carrier_hz) != 0;
	}

	void DataUnitMetaHolder::NextLine()
	{
		seen_.clear();
	}

	void DataUnitMetaHolder::Clear()
	{
		units_.clear();
		seen_.clear();
	}

	const DataUnitMetaHolder::MetaHolder* DataUnitMetaHolder::GetMetaByCarrier(int64_t carrier_hz) const
	{
		auto it = units_.find(carrier_hz);
		if (it != units_.end())
			return &(it->second);
		return nullptr;
	}

	// Own span clipped to the half-way points towards the frequency neighbours:
	// for equal-rate neighbours this splits exactly the overlap of their blocks,
	// so the lanes form a gap-free, overlap-free partition of the swept band.
	void DataUnitMetaHolder::UpdateLanes()
	{
		for (auto it = units_.begin(); it != units_.end(); ++it)
		{
			const freq_params& freq = it->second.freq;
			const double half_sr = freq.samplerate_hz > 0 ? freq.samplerate_hz / 2. : 0.;
			Limits<double> lane{ static_cast<double>(freq.carrier_hz) - half_sr,
			                     static_cast<double>(freq.carrier_hz) + half_sr };

			if (it != units_.begin())
			{
				const auto prev = std::prev(it);
				lane.low = std::max(lane.low, (prev->second.freq.carrier_hz + freq.carrier_hz) / 2.);
			}
			const auto next = std::next(it);
			if (next != units_.end())
				lane.high = std::min(lane.high, (freq.carrier_hz + next->second.freq.carrier_hz) / 2.);

			it->second.lane_hz = lane;
		}
	}

	Limits<double> DataUnitMetaHolder::GetLaneInUnits(int64_t carrier_hz, const Limits<double>& block_bounds) const
	{
		const MetaHolder* meta = GetMetaByCarrier(carrier_hz);
		if (!meta || meta->freq.samplerate_hz <= 0 || block_bounds.delta() <= 0.)
			return block_bounds;

		// block_bounds spans exactly the unit's samplerate, so its low edge is the
		// anchor for a plain Hz -> draw-units scale (the charts may show MHz).
		const double units_per_hz = block_bounds.delta() / static_cast<double>(meta->freq.samplerate_hz);
		const double block_low_hz = static_cast<double>(meta->freq.carrier_hz) - meta->freq.samplerate_hz / 2.;
		return { block_bounds.low + (meta->lane_hz.low  - block_low_hz) * units_per_hz,
		         block_bounds.low + (meta->lane_hz.high - block_low_hz) * units_per_hz };
	}
}
