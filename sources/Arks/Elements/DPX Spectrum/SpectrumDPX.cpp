#include "Utilities/aqua_log.h"
#include "SpectrumDPX.h"

#include "special_defs/analyzer_defs.h"

#include <ippvm.h>
#include <qdebug.h>

using namespace spectral_viewer;
using namespace dpx_core;
using namespace pipes; 
dpx_core::SpectrumDpx::SpectrumDpx(kDpxChartType chart_type)
{
	chart_type_ = chart_type;
	
	{
		const bool is_analyze_chart = (chart_type != kDpxChartType::kFFT);
		const auto chart_domain = is_analyze_chart ? aqua_gui::ChartDomainType::kAnalyzeDomain : aqua_gui::ChartDomainType::kFreqDomain;
		dpx_drawer_ = new ChartDPX(nullptr, chart_domain);
	}
	switch (chart_type)
	{
	case kDpxChartType::kFFT:
		pipe_line_.AddNextPipe(std::make_shared<FFtPipe>());
		pipe_line_.AddNextPipe(std::make_shared<PowerToDbPipe>());
		break;
	case kDpxChartType::kACF: 
		pipe_line_.AddNextPipe(std::make_shared<DcRemovePipe>());
		pipe_line_.AddNextPipe(std::make_shared<AcfPipe>());
		pipe_line_.AddNextPipe(std::make_shared<RmsNormPipe>(100));
		break;	
	case dpx_core::kDpxChartType::kEnvelope: 
		pipe_line_.AddNextPipe(std::make_shared<DcRemovePipe>());
		pipe_line_.AddNextPipe(std::make_shared<EnvelopePipe>());
		pipe_line_.AddNextPipe(std::make_shared<FFtPipe>());
		pipe_line_.AddNextPipe(std::make_shared<PrecisedPartSaver>(0.5, 1));
		pipe_line_.AddNextPipe(std::make_shared<ZeroFirstSamples>(0.1));
		pipe_line_.AddNextPipe(std::make_shared<RmsNormPipe>(100));

		break;	
	case dpx_core::kDpxChartType::kPhasor: 		
		pipe_line_.AddNextPipe(std::make_shared<SamplesDiffPipe>());
		pipe_line_.AddNextPipe(std::make_shared<PhasorPipe>());
		pipe_line_.AddNextPipe(std::make_shared<FFtPipe>());
		pipe_line_.AddNextPipe(std::make_shared<PrecisedPartSaver>(0.5, 1));
		pipe_line_.AddNextPipe(std::make_shared<ZeroFirstSamples>(0.1));
		pipe_line_.AddNextPipe(std::make_shared<RmsNormPipe>(100));
		break;
	case dpx_core::kDpxChartType::kPower4x: 
		pipe_line_.AddNextPipe(std::make_shared<DcRemovePipe>());
		pipe_line_.AddNextPipe(std::make_shared<LinearScalePipe>(1.));
		pipe_line_.AddNextPipe(std::make_shared<MulByItSelfPipe>()); //2 степень		
		pipe_line_.AddNextPipe(std::make_shared<MulByItSelfPipe>()); //4 степень
		pipe_line_.AddNextPipe(std::make_shared<FFtPipe>());
		pipe_line_.AddNextPipe(std::make_shared<RmsNormPipe>(100));
		break;
	}
	dpx_drawer_->SetVerticalSuffix("db");
}

dpx_core::SpectrumDpx::~SpectrumDpx()
{
	AQUA_LOG_DEBUG(ark) << " destroyed! \n";
}

bool SpectrumDpx::SendData(aqua::DataInfo const & data_info)
{
    if(data_info.data_vec.empty()) return true;
    auto &freq_info  = data_info.freq_info_;

    // Ready spectrum from the viewer's shared pipeline: draw it directly, no
    // second FFT (the spectrum is computed once in the Spectral Viewer).
    if (data_info.data_category == aqua::DataCategory::kReadyFFT)
    {
        const auto& spec = (const std::vector<float>&)data_info.data_vec;
        draw_data ready_draw;
        if (chart_type_ == kDpxChartType::kFFT) {
            Limits<double> freq_bounds = { freq_info.carrier_hz - freq_info.samplerate_hz / 2.,
                                           freq_info.carrier_hz + freq_info.samplerate_hz / 2. };
            ready_draw.freq_bounds = freq_bounds / freq_divider_;
            // The tile needs the carrier footprint to split overlapping sweep blocks.
            ready_draw.carrier_hz    = freq_info.carrier_hz;
            ready_draw.samplerate_hz = freq_info.samplerate_hz;
        }
        else {
            ready_draw.freq_bounds = dpx_drawer_->GetHorizontalMinMaxBounds();
        }
        ready_draw.time_pos = data_info.time_point;
        ready_draw.data     = spec;
        dpx_drawer_->PushData(ready_draw);
        return true;
    }

    auto &passed_data = (std::vector<Ipp32fc>&)data_info.data_vec;
	if (n_fft_ != passed_data.size()) return false;

	pipe_line_.Process(passed_data);
	draw_data draw_data;
	if (chart_type_ == kDpxChartType::kFFT) {
		Limits<double> freq_bounds = { freq_info.carrier_hz - freq_info.samplerate_hz / 2.,
									   freq_info.carrier_hz + freq_info.samplerate_hz / 2. };
		draw_data.freq_bounds = freq_bounds / freq_divider_;
		// The tile needs the carrier footprint to split overlapping sweep blocks.
		draw_data.carrier_hz    = freq_info.carrier_hz;
		draw_data.samplerate_hz = freq_info.samplerate_hz;
	}
	else
	{
		draw_data.freq_bounds = dpx_drawer_->GetHorizontalMinMaxBounds();
		detector_.Process(pipe_line_.meta->float_data.data(), pipe_line_.meta->float_data.size());
	}
    
    draw_data.time_pos    = data_info.time_point;
	draw_data.data = pipe_line_.meta->float_data;
    dpx_drawer_->PushData(draw_data);
    
    return true; 
}

bool dpx_core::SpectrumDpx::PostDove(aqua::DoveSptr const & sent_dove)
{
    if (!sent_dove) throw std::invalid_argument("Not created message sent!");
    
    auto target_val = sent_dove->target_ark;
    auto base_thought = sent_dove->base_thought;
    
    if (base_thought & aqua::DoveParrent::DoveThought::kGetWindow)
    {
        sent_dove->show_widget = dpx_drawer_;
        return true;
    }
    if(base_thought & aqua::DoveParrent::DoveThought::kAddSource)
    {
        src_info_.ark = target_val;
		Reload();
    }
    if(base_thought & aqua::DoveParrent::DoveThought::kReset)
    {
		Reload();
    }
	if (base_thought & aqua::DoveParrent::DoveThought::kActivate)
	{
		dpx_drawer_->ActivateChart(true);
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kDeactivate)
	{
		dpx_drawer_->ActivateChart(false);
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kSpecialThought) {
		const auto special_thought = sent_dove->special_thought;
		if (auto spectral_dove = std::dynamic_pointer_cast<spectral_viewer::SpectralDove>(sent_dove)) {

			if (special_thought & spectral_viewer::SpectralDove::kSetFFtOrder) {
				SetNewFftOrder(*spectral_dove->fft_order_);
			}

			if (special_thought & spectral_viewer::SpectralDove::kSetSelectionHolder) {
				selection_holder_ = *spectral_dove->sel_holder;
				dpx_drawer_->SetSelectionHolder(selection_holder_);
			}
		};
		if (auto analyze_dove = std::dynamic_pointer_cast<analyzer::AnalyzeDove>(sent_dove)) {
			if (special_thought & analyzer::AnalyzeDove::kGetHarmonicResult) {
				if (detector_.IsValid())
					analyze_dove->peaks = detector_.CalculatePeak();
				else
					analyze_dove->peaks.reset();
			}
		};
	}
    return ArkBase::PostDove(sent_dove);
}

aqua::ArkTypeDescr dpx_core::SpectrumDpx::GetType() const
{
    return { aqua::ArkCategory::kElement, aqua::ArkType::kSpectrumDpx };
}

bool dpx_core::SpectrumDpx::Reload()
{
	dpx_drawer_->ClearData();

    auto file_src = src_info_.ark.lock();
    if(!file_src) return true;
    
	auto req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kGetDescription);
	req_dove->sender = shared_from_this();
    if (!file_src->PostDove(req_dove) || !req_dove->description)
    {
        return false;
    }
    src_info_.descr = *req_dove->description;



	UpdateAxisBounds();
	
    return true;
}

void dpx_core::SpectrumDpx::SetNewFftOrder(int n_fft_order)
{
	n_fft_ = 1 << n_fft_order;
	UpdateAxisBounds();
	dpx_drawer_->ClearData();
	dpx_drawer_->SetHorizontalDiscretisation(n_fft_);
}

void dpx_core::SpectrumDpx::UpdateAxisBounds()
{
	const auto& d = src_info_.descr;

	const double SR = d.samplerate_hz;
	const double Fc = d.carrier_hz;

	Limits<double> bounds_x{};
	std::string suffix;
	double show_divider = 1.0;
	int out_size_divider = 1;
	switch (chart_type_)
	{
	case dpx_core::kDpxChartType::kACF:
	{
		double duration_sec = n_fft_ / SR;
		bounds_x = { 0.0, duration_sec * 1e3 };
		suffix = "ms";
		break;
	}

	case dpx_core::kDpxChartType::kEnvelope:
	case dpx_core::kDpxChartType::kPhasor:
	{
		double max_freq_hz = SR / 2.0;
		bounds_x = { 0.0, max_freq_hz };
		show_divider = 1e3;
		suffix = "kHz";
		out_size_divider = 2;
		break;
	}

	case dpx_core::kDpxChartType::kPower4x:
	{
		double half_band_hz = (SR / 4.0) / 2;
		bounds_x = { Fc-half_band_hz, Fc + half_band_hz };
		show_divider = 1e3;
		suffix = "kHz";
		break;
	}

	default:
	{
		bounds_x = { Fc - SR / 2.0, Fc + SR / 2.0 };
		show_divider = 1e6;
		suffix = "MHz";
		break;
	}
	}
	const auto chart_sr = (chart_type_ == dpx_core::kDpxChartType::kACF) ? SR : bounds_x.delta();

	detector_.Init(chart_type_, n_fft_ / out_size_divider, chart_sr, Fc);


	freq_divider_ = show_divider;
	bounds_x = bounds_x / freq_divider_;
	dpx_drawer_->SetHorizontalMinMaxBounds(bounds_x);
	dpx_drawer_->SetHorizontalSuffix(suffix.c_str());
}
