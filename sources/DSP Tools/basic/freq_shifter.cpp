#include "freq_shifter.h"

#include <vector>

using namespace aqua_dsp_tools;

// по формуле: toneFreq = 2π * (targetCarrier - baseCarrier) / sampleRate.
FrequencyShifter::FrequencyShifter()
    : phase_(0.0f), tone_magn_(1.0f)
{
    
}
void FrequencyShifter::Init(double baseCarrierHz, double targetCarrierHz, double sampleRateHz)
{
    double freqShift = targetCarrierHz - baseCarrierHz;

    tone_freq_ = -1 * static_cast<Ipp32f>(freqShift / sampleRateHz);
	if (tone_freq_ < 0) tone_freq_ += 1;
    tone_magn_ = 1.0f; 

    phase_ = 0.0f;
}

FrequencyShifter::~FrequencyShifter() {
}

bool FrequencyShifter::ProcessBlock(const Ipp32fc* inputData, Ipp32fc* outputData, int blockSize)
{
    if (!inputData || !outputData || blockSize <= 0)
        return false;
	if (tone_freq_ == 0) {
		ippsCopy_32fc(inputData, outputData, blockSize);
		return true;
	}
        
    if (tone_vec_.size() != static_cast<size_t>(blockSize)) {
        tone_vec_.resize(blockSize);
    }

    // Генерируем комплексный тон с сохранением фазы
    IppStatus status = ippsTone_32fc(tone_vec_.data(), blockSize, tone_magn_, tone_freq_, &phase_, ippAlgHintFast);
    if (status != ippStsNoErr) {
        return false;
    }


    status = ippsMul_32fc(inputData, tone_vec_.data(), outputData, blockSize);
    return (status == ippStsNoErr);
}

bool FrequencyShifter::ProcessBlockInPlace(Ipp32fc* data, int blockSize)
{
    if (!data || blockSize <= 0)
        return false;

    std::vector<Ipp32fc> tone(blockSize);

    // Генерируем тон с сохранением фазы
    IppStatus status = ippsTone_32fc(tone.data(), blockSize, tone_magn_, tone_freq_, &phase_, ippAlgHintFast);
    if (status != ippStsNoErr) {
        return false;
    }
    status = ippsMul_32fc_I(tone.data(), data, blockSize);
    return (status == ippStsNoErr);
}

void aqua_dsp_tools::FrequencyShifter::Clear()
{
	tone_vec_.clear();
	tone_vec_.shrink_to_fit();
}
