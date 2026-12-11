#include "SweepManager.h"

#include <algorithm>
#include <cmath>

using namespace file_source;

void SweepManager::ReInit(int64_t band_low_hz, int64_t band_high_hz,
                          int64_t sdr_sr_hz, double bw_ratio)
{
    pattern_.clear();
    index_ = 0;
    channel_bw_hz_ = 0;

    if (band_high_hz <= band_low_hz || sdr_sr_hz <= 0)
        return;

    // Channel bandwidth = receiver rate scaled by the usable-bandwidth ratio.
    double bw = static_cast<double>(sdr_sr_hz) * (bw_ratio > 0. ? bw_ratio : 1.0);
    if (bw <= 0.)
        bw = sdr_sr_hz;
    channel_bw_hz_ = static_cast<int64_t>(std::llround(bw));

    // Lay out contiguous centre-tuned channels across the span.
    const int count = static_cast<int>((band_high_hz - band_low_hz) / channel_bw_hz_);
    for (int i = 0; i < count; ++i)
    {
        const int64_t centre = static_cast<int64_t>(band_low_hz + bw * (i + 0.5));
        if (centre > band_high_hz)
            break;
        pattern_.push_back(centre);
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
