#include "Utilities/aqua_log.h"
#include "SpectralViewer.h"

#include "Elements/DPX Spectrum/SpectrumDPX.h"
#include "Elements/Static SPG/Spectrogram.h"
#include "Elements/Waterfall/WaterfallSpg.h"
#include "Scheme/ShipBuilder.h"
#include "Scheme/ArkRegistry.h"
#include "special_defs/file_souce_defs.h"
#include "special_defs/file_writer_defs.h"
#include "DSP Tools/Pipelines/BasePipes.h"

#include <qdebug.h>
#include <qmessagebox.h>
#include <QVector>

#include <cstring>
#include <utility>

using namespace spectral_viewer;
using namespace aqua_gui;

SpectralViewer::SpectralViewer()
{
	selection_holder_ = std::make_shared<aqua_gui::SelectionHolder>();
    window_ = new SpectralViewerWindow;
	{
		spectrum_ = std::make_shared<dpx_core::SpectrumDpx>(dpx_core::kDpxChartType::kFFT);
		spg_ = std::make_shared<spg_core::StaticSpg>();
		waterfall_ = std::make_shared<waterfall_core::WaterfallSpg>(); // Live waterfall for SDR sources.
		ShipBuilder		ship_builder;
		scoper_ = ship_builder.BuildNewShip(aqua::kScopeAnalyser).ark;

		auto req_dove = std::make_shared<SpectralDove>(SpectralDove::kSetSelectionHolder);
		req_dove->sel_holder = selection_holder_;
		spectrum_->PostDove(req_dove);
		spg_->PostDove(req_dove);
		if (waterfall_) waterfall_->PostDove(req_dove);

		auto dpx_window		= ShipBuilder::GetWindow(spectrum_);
		auto spg_window		= ShipBuilder::GetWindow(spg_);
		auto scoper_window	= ShipBuilder::GetWindow(scoper_);

		window_->AddWindow(SpectralViewerWindow::ChartType::kDpxSpectrum, dpx_window, spectrum_.get());
		window_->AddWindow(SpectralViewerWindow::ChartType::kStaticSpg, spg_window, spg_.get());
		window_->AddWindow(SpectralViewerWindow::ChartType::kAnalyzer, scoper_window, scoper_.get());

		// The waterfall element exposes its ChartWaterfall widget directly.
		ChartInterface* waterfall_chart = nullptr;
		if (auto wf = std::dynamic_pointer_cast<waterfall_core::WaterfallSpg>(waterfall_))
		{
			window_->AddWindow(SpectralViewerWindow::ChartType::kWaterfall, wf->GetWidget(), waterfall_.get());
			waterfall_chart = qobject_cast<ChartInterface*>(wf->GetWidget());
		}

		// Keep the chart widgets and tie each link to the SENDER's lifetime (context = a)
		// with a QPointer-guarded target, so sibling destruction order can't dangle.
		{
			dpx_chart_ = qobject_cast<ChartInterface*>(dpx_window.data());
			spg_chart_ = qobject_cast<ChartInterface*>(spg_window.data());
			waterfall_chart_ = waterfall_chart;
			QVector<QPointer<ChartInterface>> freq_charts{ dpx_chart_, spg_chart_, waterfall_chart_ };
			for (auto& a : freq_charts)
				for (auto& b : freq_charts)
					if (a && b && a != b)
					{
						// View (zoom window) sync.
						freq_sync_connections_.push_back(connect(a, &ChartInterface::FreqViewChanged, a,
							[b](const Limits<double>& f) { if (b) b->SetFreqViewBoundsMhz(f); }));
						// Hard scan-range sync (Enter/Back), so linked charts clamp the
						// wheel to the same boundary.
						freq_sync_connections_.push_back(connect(a, &ChartInterface::ScanRangeChanged, a,
							[b](const Limits<double>& f, bool enter) { if (b) b->ApplyScanRangeMhz(f, enter); }));
					}
		}

		for (const auto& window : { dpx_window, spg_window }) {
			if (QPointer<ChartInterface> derivedPtr = qobject_cast<ChartInterface*>(window.data())) {
				connect(derivedPtr, &ChartInterface::SelectionIsReady, this, &SpectralViewer::OnSelectionIsReady);
			}
		}
	}
	
	connect(window_, &SpectralViewerWindow::FftChangeNeed, this, &SpectralViewer::SetNewFftOrder);
	connect(window_, &SpectralViewerWindow::RecordSelectionNeed, this, &SpectralViewer::StartSelectionRecord);

	// The shared spectrum pipeline: FFT (fftshifted) -> power in dB. It runs once
	// per block on the worker thread; the elements receive the ready spectrum.
	fft_pipe_line_.AddNextPipe(std::make_shared<pipes::FFtPipe>());
	fft_pipe_line_.AddNextPipe(std::make_shared<pipes::PowerToDbPipe>());

	// Feed the charts from a worker thread so the file source never waits on us.
	data_queue_.Start([this](const aqua::DataInfo& info)
	{
		if (info.data_vec.empty())
			return;

		// Compute the spectrum ONCE (the main pipeline lives in the viewer). The
		// elements get a ready dB spectrum and skip their own FFT, so the spectrum
		// is never computed twice for the same block.
		aqua::DataInfo ready = info;
		if (ready.data_category != aqua::DataCategory::kReadyFFT)
		{
			fft_pipe_line_.Process((std::vector<Ipp32fc>&)ready.data_vec);
			// Hand the float spectrum over with the codebase's data_vec convention:
			// size() == ELEMENT count (floats), buffer sized for them. Swap (like the
			// source does) rather than memcpy+resize-to-bytes, which would make
			// size() a byte count and cause the consumers' (vector<float>&) cast to
			// read 4x past the buffer (heap corruption).
			ready.data_vec.swap(reinterpret_cast<std::vector<uint8_t>&>(fft_pipe_line_.meta->float_data));
			ready.data_category = aqua::DataCategory::kReadyFFT;
		}

		if (spectrum_)
			spectrum_->SendData(ready);
		if (waterfall_ && waterfall_active_.load(std::memory_order_relaxed))
			waterfall_->SendData(ready);
	}, 16, QStringLiteral("SpectralViewer"), true);
}

SpectralViewer::~SpectralViewer()
{
	// Tear down the inter-chart freq-sync links while the chart widgets are still
	// alive, so their cleanup never races sibling-widget destruction.
	for (const auto& c : freq_sync_connections_)
		QObject::disconnect(c);
	freq_sync_connections_.clear();
	// Stop the data worker before tearing down the charts it feeds.
	data_queue_.Stop();
	// Останавливаем рабочий поток спектрограммы до того, как будет уничтожен
	// график (и его tiler). Иначе поток может обратиться к уже мёртвому графику.
	if (spg_) {
		aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kStop);
		spg_->PostDove(req_dove);
	}
	if (auto locked_src = src_info_.ark.lock()) {
		aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kStop);
		locked_src->PostDove(req_dove);
	}
	AQUA_LOG_DEBUG(ark) << " destroyed! \n";
}


bool SpectralViewer::SendData(aqua::DataInfo const & data_info)
{
    if(data_info.data_vec.empty()) return true;
	// Hand off to the worker; the source reader thread is never blocked.
	data_queue_.Submit(data_info);
    return true;
}

bool SpectralViewer::PostDove(aqua::DoveSptr const & sent_dove)
{
    if (!sent_dove) throw std::invalid_argument("Not created message sent!");
    
    auto target_val = sent_dove->target_ark;
    auto base_thought = sent_dove->base_thought;
    
    if (base_thought & aqua::DoveParrent::DoveThought::kGetWindow)
    {
        sent_dove->show_widget = window_;
        return true;
    }
    if(base_thought == aqua::DoveParrent::DoveThought::kAddSource)
    {
        if (!aqua::IsSignalSource(target_val->GetType()))
            throw std::logic_error("Only signal sources are able to connect!");
		ShipBuilder::Bind_SrcSink(target_val, scoper_);
		ShipBuilder::Bind_SrcSink(shared_from_this(), scoper_);
        src_info_.ark = target_val;
		{
			aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kAddSource);
			req_dove->target_ark = target_val;
			spg_->PostDove(req_dove);
			spectrum_->PostDove(req_dove);
			if (waterfall_) waterfall_->PostDove(req_dove);
		}
    }
	if (base_thought == aqua::DoveParrent::DoveThought::kAddCmd)
	{
		if(target_val->GetType().type == ArkType::kCcmDemodulator)
			ShipBuilder::Bind_Cmd(scoper_, target_val);		
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kActivate)
	{
		window_->ActivateCur(true);
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kDeactivate)
	{
		window_->ActivateCur(false);
	}

	// The file source asks here for the current time selection, so that other
	// nodes never have to carry file ranges themselves.
	if (base_thought & aqua::DoveParrent::DoveThought::kSpecialThought)
	{
		const auto special_thought = sent_dove->special_thought;
		if (auto spectral_dove = std::dynamic_pointer_cast<SpectralDove>(sent_dove)) {
			if (special_thought & SpectralDove::SpecThought::kAskSelection) {
				auto selection = selection_holder_->GetSelection();
				aqua::Limits<double> time_bounds = selection.time_bounds;
				if (time_bounds.delta() < 0.)
					std::swap(time_bounds.low, time_bounds.high);
				spectral_dove->selection_ratio = time_bounds;
			}
		}
    }

    if(base_thought == aqua::DoveParrent::DoveThought::kReset)
    {
        return Reload();
    }

    return ArkBase::PostDove(sent_dove);
}



aqua::ArkInfo spectral_viewer::SpectralViewer::StaticArkInfo()
{
    aqua::ArkInfo info;
    info.type = { aqua::ArkCategory::kAnalyzer, aqua::kSpectralViewer };
    info.key = "spectral_viewer";
    info.title = "Spectral Viewer";
    info.icon_path = ":/buttons/button_images/spectrum.png";
    info.ports = { 1, 1, 1 }; // data in, data out (to sinks), command bus
    return info;
}

aqua::ArkTypeDescr spectral_viewer::SpectralViewer::GetType() const
{
    return { aqua::ArkCategory::kAnalyzer, aqua::kSpectralViewer };
}

QJsonObject spectral_viewer::SpectralViewer::GetSettings() const
{
    QJsonObject settings;
    if (waterfall_)
        settings.insert(QStringLiteral("waterfall"), waterfall_->GetSettings());
    if (spg_)
        settings.insert(QStringLiteral("spg"), spg_->GetSettings());
    if (window_)
        settings.insert(QStringLiteral("fft_order"), window_->GetFftOrder());
    return settings;
}

void spectral_viewer::SpectralViewer::SetSettings(const QJsonObject& settings)
{
    const QJsonValue wf = settings.value(QStringLiteral("waterfall"));
    if (waterfall_ && wf.isObject())
        waterfall_->SetSettings(wf.toObject());
    const QJsonValue spg = settings.value(QStringLiteral("spg"));
    if (spg_ && spg.isObject())
        spg_->SetSettings(spg.toObject());
    const QJsonValue fft = settings.value(QStringLiteral("fft_order"));
    if (window_ && fft.isDouble())
        window_->SetFftOrder(fft.toInt(-1));
}

void spectral_viewer::SpectralViewer::RegisterArk(std::vector<scheme::ArkRegistration>& out)
{
    out.push_back({ aqua::kSpectralViewer, {
        &SpectralViewer::StaticArkInfo,
        [](QWidget*) { return scheme::MakeArk<SpectralViewer>(); },
        scheme::ShipPresentation::kWindow } });
}

aqua::ArkInfo spectral_viewer::SpectralViewer::GetArkInfo() const
{
    return StaticArkInfo();
}

bool SpectralViewer::Reload()
{
    auto file_src = src_info_.ark.lock();
	
    if(!file_src) return true;

	// Fetch the full file description (interface part + file sample count).
	auto file_dove = std::make_shared<file_source::FileSrcDove>(file_source::FileSrcDove::kGetFileDescription);
	if (!file_src->PostDove(file_dove) || !file_dove->file_descr) {
		return false;
	}
	if (file_dove->file_descr->count_of_samples < (1 << kMinFftOrder)) {
		AQUA_LOG_WARN(ark) << "Spectral Viewer: Can not write samples! \n";
		return false;
	}
	src_info_.descr = *file_dove->file_descr; //Slices down to the interface part
	const int max_order = std::max(kMinFftOrder, static_cast<int>(std::min(log2(file_dove->file_descr->count_of_samples), 21.)));
	window_->SetMaxFFtOrder(max_order);
	
	{
		auto reset_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::DoveThought::kReset);
		spg_->PostDove(reset_dove);
		spectrum_->PostDove(reset_dove);
		if (waterfall_) waterfall_->PostDove(reset_dove);
	}

	{
		// Generic request: kInitiate means "stream the active range", which the
		// file source resolves itself (via this viewer's current selection).
		using namespace sdr_source;
		auto req_dove = std::make_shared<SdrDove>(SdrDove::kInitiate);
		req_dove->target_ark = shared_from_this();
		// The viewer wants to SEE the receiver sweep the band; recording and
		// demodulation request a fixed tuning instead (sweep_mode stays false).
		req_dove->setup.emplace();
		req_dove->setup->sweep_mode = true;
		req_dove->setup->chunk_size = std::max<int64_t>(1 << kMinFftOrder, n_fft_.load());
		req_dove->setup->carrier_hz = src_info_.descr.carrier_hz;
		req_dove->setup->banwidth_hz = src_info_.descr.samplerate_hz * src_info_.descr.bw_ratio_;
		req_dove->setup->samplerate_hz = src_info_.descr.samplerate_hz;
		const int64_t requested_sr = req_dove->setup->samplerate_hz;
		const int64_t requested_bw = req_dove->setup->banwidth_hz;
		if (!file_src->PostDove(req_dove)) {
			QMessageBox::warning(nullptr, "Cannot Send Data", "Do something with DPX or file source, or...");
		}
		// Process the parameters the receiver ACTUALLY established: kInitiate wrote
		// them back into setup (they may differ from the request - clock decimation,
		// carrier tuning grid). The per-block freq_info already carries the actual
		// band the charts draw; here we record the negotiation in the log.
		{
			const auto& act = *req_dove->setup;
			qInfo().noquote() << QStringLiteral("SpectralViewer: receiver established fc=%1Hz sr=%2Hz bw=%3Hz (requested sr=%4Hz bw=%5Hz)")
				.arg(act.carrier_hz).arg(act.samplerate_hz).arg(act.banwidth_hz)
				.arg(requested_sr).arg(requested_bw);
		}
	}

	// SDR sources stream continuously and have no file time axis to paint a
	// static spectrogram over: show the live waterfall instead. The decision is
	// made on the source CATEGORY, so a real receiver or a third-party DLL SDR
	// picks the waterfall with no change here (prompt 5.1).
	const bool is_sdr = aqua::IsSdrSource(file_src->GetType());
	waterfall_active_.store(is_sdr, std::memory_order_relaxed);
	// Enter policy per source: a file source keeps the wheel free (soft zoom only),
	// an SDR stream uses the hard scan range. The waterfall is SDR-only (hard), the
	// static spectrogram is file-only (soft).
	if (dpx_chart_) dpx_chart_->SetHardScanRange(is_sdr);
	if (spg_chart_) spg_chart_->SetHardScanRange(false);
	if (waterfall_chart_) waterfall_chart_->SetHardScanRange(true);
	// Mutually exclusive band chart: SDR -> live Waterfall, file -> Static
	// Spectrogram. The side button re-purposes itself so only one is ever shown.
	window_->SetSdrMode(is_sdr);
	qInfo().noquote() << QStringLiteral("SpectralViewer reload: source type=%1 -> %2 chart")
		.arg(static_cast<int>(file_src->GetType().type))
		.arg(is_sdr ? QStringLiteral("waterfall") : QStringLiteral("static-spectrogram"));

    return true;
}

void SpectralViewer::SetNewFftOrder(int n_fft_order)
{
	int new_fft = 1 << n_fft_order;
	if (n_fft_ == new_fft) return;
	n_fft_ = new_fft;
	auto file_src = src_info_.ark.lock();
	if (!file_src) return;

		auto spectral_dove = std::make_shared<SpectralDove>(SpectralDove::SpecThought::kSetFFtOrder);
		spectral_dove->fft_order_ = n_fft_order;
		spg_->PostDove(spectral_dove);
		spectrum_->PostDove(spectral_dove);
		if (waterfall_) waterfall_->PostDove(spectral_dove);

	

	auto file_src_dove = std::make_shared<sdr_source::SdrDove>(sdr_source::SdrDove::kSetChunkSize);
	file_src_dove->target_ark = shared_from_this();
	file_src_dove->setup.emplace()->chunk_size = n_fft_;
	if (!file_src->PostDove(file_src_dove)) {
		QMessageBox::warning(nullptr, "Cannot Send Data", "Do something with DPX or file source, or..."  );
	}
}

void spectral_viewer::SpectralViewer::StartSelectionRecord()
{
	auto front_arks = GetSinkArks();
	for (auto front_iter : front_arks) {
		if (front_iter->GetType().type == aqua::kSelectionWriter) {
			auto analyze_dove = std::make_shared<file_writer::FileWriterDove>(file_writer::FileWriterDove::kRecordSelection);
			auto cur_sel = selection_holder_->GetSelection();
			if (cur_sel.freq_bounds.delta() < 0) std::swap(cur_sel.freq_bounds.low, cur_sel.freq_bounds.high);
			if (cur_sel.time_bounds.delta() < 0) std::swap(cur_sel.time_bounds.low, cur_sel.time_bounds.high);
			analyze_dove->freq_bounds_hz = cur_sel.freq_bounds * 1e6;
			analyze_dove->file_bounds_ratio = cur_sel.time_bounds;
			if (!cur_sel.time_bounds.delta() || !analyze_dove->freq_bounds_hz.delta()) return;
			front_iter->PostDove(analyze_dove);
		}
	}
}

void spectral_viewer::SpectralViewer::OnSelectionIsReady()
{
	auto analyze_dove = std::make_shared<analyzer::AnalyzeDove>(analyzer::AnalyzeDove::kInitWithFile);
	auto cur_sel = selection_holder_->GetSelection();
	if (cur_sel.freq_bounds.delta() < 0) std::swap(cur_sel.freq_bounds.low, cur_sel.freq_bounds.high);
	if (cur_sel.time_bounds.delta() < 0) std::swap(cur_sel.time_bounds.low, cur_sel.time_bounds.high);
	analyze_dove->freq_bounds_hz = cur_sel.freq_bounds;
	analyze_dove->file_bounds_ratio = cur_sel.time_bounds;
	scoper_->PostDove(analyze_dove);
}


