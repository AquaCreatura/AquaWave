#pragma once
#include "../basic/freq_shifter.h"
#include "ark_defs.h"
#include "ResamplersImpl/ResamperInterface.h"

#include <memory>

namespace aqua_resampler
{

	class ResamplerManager
	{
	public:
		ResamplerManager();
		~ResamplerManager();

		void SetSettings(const ResamplerSettings& settings);
		void FreeResources();

bool SetBaseParams(const int64_t carrier_hz, const int64_t samplerate_hz);
	bool SetTargetParams(const int64_t target_fc_hz, int64_t& target_fs_hz, const int64_t target_bw_hz);

	// Ровная часть полосы канала после ресемплинга: половина полосы без
	// переходной полосы FIR (Blackman, длина ограничена 1024 отсчётами).
	// Нужна свипу: шаг перестройки должен быть не шире этой полосы, иначе
	// стык соседних блоков попадает на спад АЧХ и на картинке виден провал.
	static double UsableHalfBandwidthHz(const int64_t bw_hz, const int64_t base_sr_hz);


		bool ProcessBlock(const Ipp32fc* input_data, size_t size);
		std::vector<Ipp32fc>& GetProcessedData();

	private:
		ResamplerSettings                   settings_;
		double                              resample_ratio_;
		aqua::freq_params				base_params_;

		std::unique_ptr<ResamplerInterface> mr_resampler_;
		std::unique_ptr<ResamplerInterface> precise_resampler_;
		aqua_dsp_tools::FrequencyShifter    freq_shifter_;

		std::vector<Ipp32fc>                processed_data_;
		std::vector<Ipp32fc>                shifted_data_;
		std::vector<Ipp32fc>				mr_output_;
	};

}
