#include "WaterfallSpg.h"

#include "Utilities/aqua_log.h"
#include "special_defs/spectral_viewer_defs.h"

using namespace waterfall_core;
using namespace aqua;

WaterfallSpg::WaterfallSpg() : chart_(new ChartWaterfall())
{
    pipe_line_.AddNextPipe(std::make_shared<pipes::FFtPipe>());
    pipe_line_.AddNextPipe(std::make_shared<pipes::PowerToDbPipe>());
}

WaterfallSpg::~WaterfallSpg()
{
    AQUA_LOG_DEBUG(ark) << "WaterfallSpg destroyed! \n";
}

bool WaterfallSpg::SendData(aqua::DataInfo const& data_info)
{
    if (data_info.data_vec.empty()) return true;
    if (!chart_) return true;

    auto& freq_info = data_info.freq_info_;
    const double sr = freq_info.samplerate_hz > 0 ? freq_info.samplerate_hz : 1.;

    // Frequency in MHz on the horizontal axis (matches the spectrum chart).
    draw_data dd;
    dd.freq_bounds = { (freq_info.carrier_hz - sr / 2.) / 1e6,
                       (freq_info.carrier_hz + sr / 2.) / 1e6 };
    dd.carrier_hz = freq_info.carrier_hz;
    dd.samplerate_hz = freq_info.samplerate_hz;
    // Real elapsed time from the source (it already folds in the sweep dwell
    // pause), so the waterfall scrolls in wall-clock seconds as the prompt asks
    // (point 5.4) and a held channel occupies the right number of rows. Fall back
    // to the locally accumulated duration only if the source sent no timestamp.
    dd.time_pos = data_info.time_point > 0. ? data_info.time_point : time_acc_sec_;

    switch (data_info.data_category)
    {
    case aqua::DataCategory::kReadyFFT:
        // Ready dB spectrum from the viewer's shared pipeline: no second FFT.
        dd.data = (const std::vector<float>&)data_info.data_vec;
        break;
    case aqua::DataCategory::kBinary:
        // Opaque raw bytes: nothing to turn into a spectrum line. Skip the block.
        return true;
    default:
        // IQ (k32fc, or k16sc already widened to 32fc by the source's existing
        // ConvertBlockToCplex mechanism): run the local FFT + power pipeline.
        auto& iq = (std::vector<Ipp32fc>&)data_info.data_vec;
        pipe_line_.Process(iq);
        dd.data = pipe_line_.meta->float_data;
        // Keep the local clock as the fallback reference.
        time_acc_sec_ += static_cast<double>(iq.size()) / sr;
        break;
    }

    chart_->PushData(dd);

    if (++received_lines_ <= 2 || received_lines_ % 5000 == 0)
        qInfo().noquote() << QStringLiteral("Waterfall line #%1: freq=[%2..%3]MHz t=%4s bins=%5 cat=%6")
            .arg(received_lines_)
            .arg(dd.freq_bounds.low, 0, 'f', 3).arg(dd.freq_bounds.high, 0, 'f', 3)
            .arg(dd.time_pos, 0, 'f', 2)
            .arg(static_cast<int>(dd.data.size()))
            .arg(static_cast<int>(data_info.data_category));

    return true;
}

bool WaterfallSpg::PostDove(aqua::DoveSptr const& sent_dove)
{
    if (!sent_dove) throw std::invalid_argument("Not created message sent!");
    auto target_val = sent_dove->target_ark;
    auto base_thought = sent_dove->base_thought;

    if (base_thought & DoveParrent::DoveThought::kGetWindow)
    {
        if (chart_) sent_dove->show_widget = chart_;
        return true;
    }
    if (base_thought & DoveParrent::DoveThought::kAddSource)
    {
        src_info_.ark = target_val;
    }
    if (base_thought & DoveParrent::DoveThought::kReset)
    {
        Reload();
    }
    if (base_thought & DoveParrent::DoveThought::kActivate)
    {
        if (chart_) chart_->ActivateChart(true);
    }
    if (base_thought & DoveParrent::DoveThought::kDeactivate)
    {
        if (chart_) chart_->ActivateChart(false);
    }
    if (base_thought & DoveParrent::DoveThought::kSpecialThought)
    {
        const auto special_thought = sent_dove->special_thought;
        if (auto spectral_dove = std::dynamic_pointer_cast<spectral_viewer::SpectralDove>(sent_dove))
        {
            if (special_thought & spectral_viewer::SpectralDove::kSetSelectionHolder && spectral_dove->sel_holder)
            {
                if (chart_) chart_->SetSelectionHolder(*spectral_dove->sel_holder);
            }
            if (special_thought & spectral_viewer::SpectralDove::kSetFFtOrder && spectral_dove->fft_order_)
            {
                fft_order_ = *spectral_dove->fft_order_;
                if (chart_) chart_->SetFftOrder(fft_order_);
            }
        }
    }
    return ArkBase::PostDove(sent_dove);
}

bool WaterfallSpg::Reload()
{
    time_acc_sec_ = 0.;

    // Adopt the source's frequency span so the axes are ready before the first
    // live line arrives.
    if (auto src = src_info_.ark.lock())
    {
        auto req = std::make_shared<DoveParrent>(DoveParrent::kGetDescription);
        if (src->PostDove(req) && req->description)
        {
            src_info_.descr = *req->description;
            const double sr = src_info_.descr.samplerate_hz > 0 ? src_info_.descr.samplerate_hz : 1.;
            if (chart_)
            {
                chart_->SetHorizontalMinMaxBounds({ (src_info_.descr.carrier_hz - sr / 2.) / 1e6,
                                                    (src_info_.descr.carrier_hz + sr / 2.) / 1e6 });
            }
        }
    }
    // The chart owns the period / vertical time axis (and the panel that edits it),
    // so a reload only clears the accumulated stream history, not the tuning.
    if (chart_)
        chart_->ClearData();
    return true;
}

aqua::ArkTypeDescr waterfall_core::WaterfallSpg::GetType() const
{
    return { aqua::ArkCategory::kElement, aqua::kWaterfall };
}

QJsonObject waterfall_core::WaterfallSpg::GetSettings() const
{
    QJsonObject settings;
    if (chart_)
        settings.insert(QStringLiteral("duration_sec"), chart_->GetDuration());
    return settings;
}

void waterfall_core::WaterfallSpg::SetSettings(const QJsonObject& settings)
{
    if (!chart_)
        return;
    // Reopen the saved waterfall at its stored time window (the panel clamps it).
    chart_->SetDuration(settings.value(QStringLiteral("duration_sec")).toDouble(10.));
}
