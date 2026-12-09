#include "BasePipes.h"

#include <ippvm.h>

#include <algorithm>

using namespace pipes;
//===================================================== FFt ====================================================
bool FFtPipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto &passed_data = meta_data->complex_float_data;
	auto &processed_data = meta_data->float_data;

	if (passed_data.empty()) {
		if (processed_data.empty()) return false;
		passed_data.resize(processed_data.size());
		ippsRealToCplx_32f(processed_data.data(), nullptr, passed_data.data(), passed_data.size());
	}

	auto &transformed_data = meta_data->buffer_32fc; 
	transformed_data.resize(passed_data.size());
	fft_worker_.EnableSwapOnForward(true);
	if (!fft_worker_.ForwardFFT(passed_data, transformed_data))
		return false;
	passed_data.swap(transformed_data);
	transformed_data.clear();
	processed_data.resize(passed_data.size());
	ippsPowerSpectr_32fc(passed_data.data(), processed_data.data(), processed_data.size());
	return true;
}

//========================================================== Acf ===========================================================
bool AcfPipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto &passed_data = meta_data->complex_float_data;
	auto &processed_data = meta_data->float_data;
	if (passed_data.size() < 16) return false;

	acf_worker_.AbsProcess32fc( passed_data, processed_data, ippAlgAuto | ippsNormA );
	
	const int samples_to_zero =  std::max(2ui64, processed_data.size() / 100); //Чтобы лучше нормировалось
	ippsZero_32f(processed_data.data(), samples_to_zero);
	return true;
}
//========================================================= EnvelopePipe ========================================

bool pipes::EnvelopePipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto &complex_data = meta_data->complex_float_data;
	auto &float_data = meta_data->float_data;

	float_data.resize(complex_data.size());
	ippsMagnitude_32fc(complex_data.data(), float_data.data(), float_data.size());
	complex_data.clear(); //Больше неактуально
	return true;
}

//================================ PhasorPipe =============================

bool pipes::PhasorPipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto &complex_data = meta_data->complex_float_data;
	auto &float_data = meta_data->float_data;

	float_data.resize(complex_data.size());
	ippsPhase_32fc(complex_data.data(), float_data.data(), float_data.size());
	complex_data.clear();

	ippsAbs_32f_I(float_data.data(), float_data.size()); 
	//ippsMulC_32f_I(1, float_data.data(), float_data.size());
	return true;
}

//============================== MulByItSelfPipe ===============================

bool pipes::MulByItSelfPipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto &complex_data = meta_data->complex_float_data;
	ippsSqr_32fc_I(complex_data.data(), complex_data.size()); //2
	return true;
}



bool pipes::SamplesDiffPipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto &base = meta_data->complex_float_data;

	const int N = static_cast<int>(base.size());
	if (N < 2) return false;
	auto &res = meta_data->buffer_32fc;
	res.resize(N);

	ippsMulByConj_32fc_A11(
		base.data() + 1, // src1: x[i]
		base.data(),     // src2: x[i-1]
		res.data() + 1, // dst
		N - 1
	);
	res.swap(base);
	base[0] = { 0.f, 0.f };

	return true;
}

bool pipes::PowerToDbPipe::DoProcess(PipeHolder::sptr meta_data)
{
	// Вычисляем магнитуду (амплитуду) комплексных чисел.
	ProcessData(meta_data->float_data.data(), meta_data->float_data.size());
	return true;
}

void pipes::PowerToDbPipe::ProcessData(Ipp32f* passed_data_ptr, size_t passed_data_size)
{
	ippsAddC_32f_I(0.0001, passed_data_ptr, passed_data_size);
	ippsLog10_32f_A11(passed_data_ptr, passed_data_ptr, passed_data_size);
	ippsMulC_32f_I(10, passed_data_ptr, passed_data_size);
}

pipes::PrecisedPartSaver::PrecisedPartSaver(double start_ratio, double end_ratio): start_ratio_(start_ratio), end_ratio_(end_ratio)
{
}

bool pipes::PrecisedPartSaver::DoProcess(PipeHolder::sptr meta_data)
{
	auto process = [this](auto& vec)
	{
		const size_t total = vec.size();
		if (total == 0) return;
		const auto low = static_cast<size_t>(std::llround(start_ratio_ * total));
		const auto high = static_cast<size_t>(std::llround(end_ratio_ * total));
		aqua::Limits<size_t> pos_bounds = { low, high };
	

		// защита от выхода за границы
		if (pos_bounds.delta() <= 0) {
			vec.clear();
			return;
		}
		// если это не первая часть — сдвигаем
		if (pos_bounds.low > 0) {
			std::move(vec.begin() + pos_bounds.low,
				vec.begin() + pos_bounds.high,
				vec.begin());
		}

		vec.resize(pos_bounds.delta());
	};

	process(meta_data->float_data);
	process(meta_data->complex_float_data);
	return true;
}

pipes::ZeroFirstSamples::ZeroFirstSamples(const double zero_ratio) : zero_ratio_(zero_ratio)
{
}

bool pipes::ZeroFirstSamples::DoProcess(PipeHolder::sptr meta_data)
{
	ippsZero_32f(meta_data->float_data.data(), meta_data->float_data.size() * zero_ratio_);
	ippsZero_32fc(meta_data->complex_float_data.data(), meta_data->complex_float_data.size() * zero_ratio_);
	return true;
}

pipes::ResamplerPipe::ResamplerPipe(int64_t passed_sr, int64_t need_sr, int64_t need_bw)
{
	man_.SetBaseParams(0, passed_sr);
	man_.SetTargetParams(0, need_sr, need_bw);
}

pipes::ResamplerPipe::ResamplerPipe(int64_t passed_fc, int64_t passed_sr, int64_t need_fc, int64_t need_sr, int64_t need_bw)
{
	man_.SetBaseParams(passed_fc, passed_sr);
	man_.SetTargetParams(need_fc, need_sr, need_bw);
}

bool pipes::ResamplerPipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto &passed = meta_data->complex_float_data;
	if (!man_.ProcessBlock(passed.data(), passed.size()))
		return false;
	auto &processed = man_.GetProcessedData();
	std::swap(passed, processed);
	return true;
}

bool pipes::DcRemovePipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto& data = meta_data->complex_float_data;

	if (data.empty())
		return false;

	Ipp32fc mean = { 0.0f, 0.0f };

	ippsMean_32fc( data.data(), static_cast<int>(data.size()), &mean, ippAlgHintAccurate);

	ippsSubC_32fc_I( mean, data.data(), static_cast<int>(data.size()));

	return true;
}

bool pipes::MulByConstPipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto& complex_data = meta_data->complex_float_data;
	ippsMulC_32f_I(mul_koeff_, reinterpret_cast<float*>(complex_data.data()), complex_data.size() * 2); //2
	return true;
}

bool pipes::SqrtPipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto& float_data = meta_data->float_data;
	ippsSqrt_32f_I(reinterpret_cast<float*>(float_data.data()), float_data.size()); //2
	return true;
}

bool pipes::RmsNormPipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto& float_data = meta_data->float_data;
	float norm_val = 1.f;
	IppStatus status = ippsNorm_L2_32f(float_data.data(), float_data.size(), &norm_val);
	if (status != ippStsNoErr) {
		return false;
	}
	constexpr float EPSILON = 1e-12f;
	if (norm_val < EPSILON || !std::isfinite(norm_val)) {
		return false;
	}
	ippsDivC_32f_I(norm_val / upscale_val_, float_data.data(), float_data.size());
	return true;
}

bool pipes::LinearScalePipe::DoProcess(PipeHolder::sptr meta_data)
{
	auto& data = meta_data->complex_float_data;
	if (data.empty()) return true;

	Ipp32f max_abs = 0;
	ippsMaxAbs_32f(reinterpret_cast<float*>(data.data()), data.size() * 2, &max_abs);

	ippsMulC_32f_I(target_koeff_ / max_abs, reinterpret_cast<float*>(data.data()), data.size() * 2);

	return true;
}
