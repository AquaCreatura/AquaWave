#pragma once
// WaterfallSpg.h - the streaming spectrogram ("waterfall") element.
//
// Mirrors spg_core::StaticSpg but is driven purely by the incoming live stream
// (SendData), which is what an SDR / SDR-imitator source produces. It renders
// through ChartWaterfall -> ChartTiler -> WaterfallTile, so it shares the whole
// chart infrastructure (zoom, bounds, memory reuse) instead of being a bespoke
// widget. The Spectral Viewer shows this instead of the static spectrogram
// whenever its source is a signal source that is not a plain file source.

#include "Arks/Interfaces/base_impl/ark_base.h"
#include "DSP Tools/Pipelines/BasePipes.h"
#include "GUI/Charts/Waterfall/ChartWaterfall.h"

#include <qpointer.h>

namespace waterfall_core
{
    class WaterfallSpg : public aqua::ArkBase
    {
    public:
        WaterfallSpg();
        ~WaterfallSpg();

        virtual bool SendData(aqua::DataInfo const& data_info) override;
        virtual bool PostDove(aqua::DoveSptr const& sent_dove) override;
        aqua::ArkTypeDescr GetType() const override;

        // Persist the visible time window (seconds) with the scheme, so a saved
        // waterfall reopens at the period the user set on the panel.
        QJsonObject GetSettings() const override;
        void SetSettings(const QJsonObject& settings) override;

        // The widget to embed in the viewer's chart slot.
        QWidget* GetWidget() const { return chart_.data(); }

    protected:
        bool Reload();

        QPointer<ChartWaterfall>        chart_;
        SourceArk                       src_info_;
        pipes::SimplePipeLine           pipe_line_;
        double                          time_acc_sec_{ 0. };
        int                             fft_order_{ 10 };
        int64_t                         received_lines_{ 0 };
    };
}
