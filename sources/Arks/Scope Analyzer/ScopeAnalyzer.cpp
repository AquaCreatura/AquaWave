#include "Utilities/aqua_log.h"
#include "ScopeAnalyzer.h"

#include "Arks/Demodulation/AquaDemod.h"
#include "Elements/DPX Spectrum/SpectrumDPX.h"
#include "Elements/Static SPG/Spectrogram.h"
#include "Scheme/ShipBuilder.h"
#include "Scheme/ArkRegistry.h"
#include "special_defs/demodulator_defs.h"
#include "special_defs/file_souce_defs.h"
#include "special_defs/sdr_source_defs.h"

#include <ippvm.h>
#include <qdebug.h>
#include <qmessagebox.h>

using namespace aqua;
using namespace scope_analyzer;
using namespace spectral_viewer;
using namespace analyzer;
ScopeAnalyzer::ScopeAnalyzer()
{
    window_ = new ScopeAnalyzerWindow;

	//Определяем графики гармонического анализа
	{
		charts_[analz_chart_type::kAcf]			 = std::make_shared<dpx_core::SpectrumDpx>(dpx_core::kDpxChartType::kACF);
		charts_[analz_chart_type::kAcf].need_resampler = false;

		// Вместо Constellation используем AquaDemod в компактном режиме:
		// он сам управляет источником (Start/Stop) и рисует созвездие.
		charts_[analz_chart_type::kConstellation] = std::make_shared<demodulator::AquaDemod>(true);
		charts_[analz_chart_type::kConstellation].need_resampler = false;
		charts_[analz_chart_type::kConstellation].self_driven = true;

		charts_[analz_chart_type::kPhasorSpectrum]	= std::make_shared<dpx_core::SpectrumDpx>(dpx_core::kDpxChartType::kPhasor);
		charts_[analz_chart_type::kEnvelopeSpectrum]	= std::make_shared<dpx_core::SpectrumDpx>(dpx_core::kDpxChartType::kEnvelope);
		charts_[analz_chart_type::kPowerSpectrum]		= std::make_shared<dpx_core::SpectrumDpx>(dpx_core::kDpxChartType::kPower4x);
		
		for (auto chart_type : { analz_chart_type::kAcf, analz_chart_type::kPowerSpectrum , analz_chart_type::kPhasorSpectrum, analz_chart_type::kEnvelopeSpectrum, analz_chart_type::kConstellation }) {
			auto chart_window = ShipBuilder::GetWindow(charts_[chart_type]);
			window_->AddChartWindow(chart_window, chart_type);
			// Вид модуляции демодулятора показываем как текущее значение.
			if (chart_type == analz_chart_type::kConstellation) {
				if (auto* demod_window = qobject_cast<AquaDemodWindow*>(chart_window.data())) {
					window_->UpdateHarmonicResult(analz_chart_type::kConstellation, 0., demod_window->GetModulation());
					connect(demod_window, &AquaDemodWindow::ModulationChanged, this, [this](const QString& modulation) {
						window_->UpdateHarmonicResult(analz_chart_type::kConstellation, 0., modulation);
					});
				}
			}
		}
	}
	window_->ActivateWindow(analz_chart_type::kPowerSpectrum);
	resampler_.SetPrecision(0);
	connect(window_, &ScopeAnalyzerWindow::FftChangeNeed, this, &ScopeAnalyzer::SetNewFftOrder);
	info_timer_.setInterval(1000); // Интервал 1 секунда (1000 мс), задается один раз
	info_timer_.callOnTimeout(this, &ScopeAnalyzer::UpdateHarmonicInfo);

	// Run resampling + chart feeding on a worker thread so the source is not
	// throttled by the analyser.
	data_queue_.Start([this](const aqua::DataInfo& passed_unit)
	{
		int cur_block_size = (int)n_fft_.load();
		if (passed_unit.data_vec.size() != (size_t)(cur_block_size * sizeof(Ipp32fc)))
			return;
		for (auto chart_iter : charts_) {
			if (chart_iter.second.self_driven) continue;
			if (!chart_iter.second.need_resampler)
				chart_iter.second->SendData(passed_unit);
		}

		auto& resampled = (std::vector<Ipp32fc>&)resampled_unit_.data_vec;
		resampler_.ProcessData((std::vector<Ipp32fc>&)passed_unit.data_vec, resampled_buff_);
		resampled_unit_.freq_info_.carrier_hz = passed_unit.freq_info_.carrier_hz;
		const int count_of_parts = resampled_buff_.size() / cur_block_size;
		for (int part_counter = 0; part_counter < count_of_parts; part_counter++) {
			resampled.assign(resampled_buff_.data() + cur_block_size * part_counter,
				resampled_buff_.data() + cur_block_size * (part_counter + 1));
			for (auto chart_iter : charts_) {
				if (chart_iter.second.self_driven) continue;
				if (chart_iter.second.need_resampler)
					chart_iter.second->SendData(resampled_unit_);
			}
		}
	}, 8, QStringLiteral("Scoper"), true);
}

ScopeAnalyzer::~ScopeAnalyzer()
{
	// Stop the data worker before the charts it feeds are torn down.
	data_queue_.Stop();
	// Останавливаем встроенный демодулятор, пока он ещё жив: иначе его читатель
	// у источника остаётся работать и бросает исключение при отправке данных.
	const auto demod = charts_.find(analz_chart_type::kConstellation);
	if (demod != charts_.end()) {
		if (auto aqua_demod = std::dynamic_pointer_cast<demodulator::AquaDemod>(demod->second))
			aqua_demod->PostDove(std::make_shared<DoveParrent>(DoveParrent::kStop));
	}
	AQUA_LOG_DEBUG(ark) << " destroyed! \n";
}

bool ScopeAnalyzer::SendData(aqua::DataInfo const & passed_unit)
{
	if (!is_active_)
		return false;
	// Hand off to the worker; the source reader thread returns immediately.
	data_queue_.Submit(passed_unit);
	return true;
}


// Обрабатывает сообщения "Dove".
// sent_dove: Умный указатель на сообщение Dove.
bool ScopeAnalyzer::PostDove(aqua::DoveSptr const & sent_dove)
{
    // Если сообщение недействительно, выбрасываем исключение.
    if (!sent_dove) throw std::invalid_argument("Not created message sent!");
    
    // Получаем целевое значение и "мысль" из сообщения.
    auto target_val = sent_dove->target_ark;
    auto base_thought = sent_dove->base_thought;
    
    // Если "мысль" - запрос на диалог.
    if (base_thought & aqua::DoveParrent::DoveThought::kGetWindow)
    {
        // Прикрепляем отрисовщик спектра к виджету сообщения.
        sent_dove->show_widget = window_;
        return true; // Запрос обработан.
    }
    if(base_thought == aqua::DoveParrent::DoveThought::kAddSource)
    {
        if (aqua::IsSignalSource(target_val->GetType()))
			source_info_.ark = target_val;
        Reload();
    }
    //
    if(base_thought == aqua::DoveParrent::DoveThought::kReset)
    {
        return Reload();
    }
	if (base_thought & aqua::DoveParrent::DoveThought::kActivate)
	{
		ActivateNode(true);
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kDeactivate)
	{
		ActivateNode(false);
	}

	if (base_thought & aqua::DoveParrent::DoveThought::kGetDescription)
	{
		sent_dove->description = selection_descr_;
		for (auto chart_iter : charts_) {
			if ((chart_iter.second == sent_dove->sender) && (chart_iter.second.need_resampler)) {
				sent_dove->description->samplerate_hz = resampled_samplerate_;
			}
		}
		
	}
	if (base_thought == aqua::DoveParrent::DoveThought::kSpecialThought) {
		const auto special_thought = sent_dove->special_thought;
		if (auto spectral_dove = std::dynamic_pointer_cast<analyzer::AnalyzeDove>(sent_dove)) {

			if (special_thought & analyzer::AnalyzeDove::kInitWithFile) {
				selection_time_bounds_ = spectral_dove->file_bounds_ratio;
				selection_freq_bounds_ = spectral_dove->freq_bounds_hz * 1.e6;
				SendDemodInitialise();
				if (is_active_) ActivateNode(true);
			}
		};
	}
    // Передаём сообщение базовому классу для дальнейшей обработки.
    return ArkBase::PostDove(sent_dove);
}

aqua::ArkInfo scope_analyzer::ScopeAnalyzer::StaticArkInfo()
{
    aqua::ArkInfo info;
    info.type = { aqua::ArkCategory::kAnalyzer, aqua::kScopeAnalyser };
    info.key = "scope_analyzer";
    info.title = "Scope Analyzer";
    info.icon_path = ":/buttons/button_images/analyze_icon.png";
    info.ports = { 1, 1, 1 };
    return info;
}

aqua::ArkTypeDescr scope_analyzer::ScopeAnalyzer::GetType() const
{
    return { aqua::ArkCategory::kAnalyzer, aqua::kScopeAnalyser };
}

void scope_analyzer::ScopeAnalyzer::RegisterArk(std::vector<scheme::ArkRegistration>& out)
{
    out.push_back({ aqua::kScopeAnalyser, {
        &ScopeAnalyzer::StaticArkInfo,
        [](QWidget*) { return scheme::MakeArk<ScopeAnalyzer>(); },
        scheme::ShipPresentation::kWindow } });
}

aqua::ArkInfo scope_analyzer::ScopeAnalyzer::GetArkInfo() const
{
    return StaticArkInfo();
}
void scope_analyzer::ScopeAnalyzer::ActivateNode(const bool do_activate)
{	
	window_->ActivateWindow(do_activate ? window_->GetCurrentChart() : analz_chart_type::undefined);
	if (do_activate) {		
		info_timer_.start();
		Restart();
	}
	else {
		info_timer_.stop();
		if (auto file_src = source_info_.ark.lock()) {
			auto req_dove = std::make_shared<DoveParrent>(DoveParrent::kStop);
			req_dove->target_ark = shared_from_this();
			file_src->PostDove(req_dove);
		}
	}
	is_active_ = do_activate;
}
void scope_analyzer::ScopeAnalyzer::UpdateHarmonicInfo()
{
	auto req_dove = std::make_shared<analyzer::AnalyzeDove>(analyzer::AnalyzeDove::kGetHarmonicResult);
	for (auto chart_iter : charts_) {		
		chart_iter.second->PostDove(req_dove);
		if (req_dove->peaks) {
			auto &vec_of_peaks = *req_dove->peaks;	
			estimator_.SetLocalisedPeaks(chart_iter.first, *req_dove->peaks);
		}		
	}
	{
		estimator_.Estimate();
		window_->UpdateHarmonicResult(analz_chart_type::kAcf,				estimator_.GetAcfMsec().value_or(0.));
		window_->UpdateHarmonicResult(analz_chart_type::kPhasorSpectrum,	estimator_.GetSymbolRateHz().value_or(0.));
		window_->UpdateHarmonicResult(analz_chart_type::kEnvelopeSpectrum,	estimator_.GetSymbolRateHz().value_or(0.));
		window_->UpdateHarmonicResult(analz_chart_type::kPowerSpectrum,		estimator_.GetCarrierHz().value_or(0.));

	}

	// Встроенный демодулятор получает выделение и оценённые параметры.
	SendDemodInitialise();
}

bool ScopeAnalyzer::Reload()
{
	auto file_src = source_info_.ark.lock();

	if (!file_src) return true;	
	{
		auto req_dove = std::make_shared<file_source::FileSrcDove>(file_source::FileSrcDove::kGetFileDescription);
		if (!file_src->PostDove(req_dove) || !req_dove->file_descr) {
			return false;
		}
		source_info_.descr = *req_dove->file_descr; //Slices down to the interface part
		source_count_of_samples_ = req_dove->file_descr->count_of_samples;
	}
	return true;
}

bool ScopeAnalyzer::Restart()
{
	auto file_src = source_info_.ark.lock();
	if (selection_time_bounds_.delta() == 0) return false;
	if (!file_src) return false;

	selection_descr_.bw_ratio_ = source_info_.descr.bw_ratio_;
	selection_descr_.carrier_hz = selection_freq_bounds_.mid();



	{
		// Generic source request: no time range here, the file source resolves
		// it from the Spectral Viewer's current selection.
		auto req_dove = std::make_shared<sdr_source::SdrDove>();
		req_dove->special_thought = sdr_source::SdrDove::kInitiate;
		req_dove->target_ark = shared_from_this();

		req_dove->setup.emplace();
		auto &setup = req_dove->setup;
		setup->carrier_hz = selection_descr_.carrier_hz;
		setup->chunk_size = n_fft_.load();		
		setup->banwidth_hz	 = selection_freq_bounds_.delta();
		setup->samplerate_hz = setup->banwidth_hz / source_info_.descr.bw_ratio_;

		if (!file_src->PostDove(req_dove))
		{
			QMessageBox::warning( nullptr, "Cannot Send Data", "Do something with DPX or file source, or...");
			return false;
		}
		// Configure from what the receiver ACTUALLY established (it may decimate
		// from its clock or snap the carrier): kInitiate wrote the established
		// values back into setup, so read them from there, not the request.
		const aqua::InitParams eff = *req_dove->setup;
		selection_descr_.samplerate_hz = eff.samplerate_hz; //Выставляем фактическую ЧД
		selection_descr_.carrier_hz    = eff.carrier_hz;
		resampled_samplerate_ = eff.banwidth_hz * 2;
		resampler_.Init(eff.samplerate_hz, resampled_samplerate_, eff.samplerate_hz);
		resampled_unit_.freq_info_.samplerate_hz = resampled_samplerate_;
	}
	const int64_t selection_samples = static_cast<int64_t>(
		selection_time_bounds_.delta() * source_count_of_samples_ *
		selection_descr_.samplerate_hz / source_info_.descr.samplerate_hz);


	estimator_.Reset();
	estimator_.SetBaseCarrier(selection_descr_.carrier_hz);
	estimator_.SetBandwidth(selection_descr_.samplerate_hz);

	if (!inner_attached_) {
		for (auto chart_iter : charts_) {
			// Демодулятор сам читает источник, на ScopeAnalyser его не биндим.
			if (chart_iter.second.self_driven) continue;
			ShipBuilder::Bind_SrcSink(shared_from_this(), chart_iter.second);
		}
		inner_attached_ = true;
	}
	// Демодулятор (график созвездия) подключаем напрямую к файловому
	// источнику, чтобы его кнопка Start/Stop управляла своим читателем.
	if (!demod_attached_) {
		const auto demod = charts_.find(analz_chart_type::kConstellation);
		if (demod != charts_.end() && demod->second.self_driven) {
			ShipBuilder::Bind_SrcSink(file_src, demod->second);
			demod_attached_ = true;
		}
	}
	// Демодулятор читает то же выделение, что и анализатор.
	SendDemodInitialise();
	

	const int max_order = std::min(log2(std::max<int64_t>(1, selection_samples)), 21.);

	auto req_dove = std::make_shared<spectral_viewer::SpectralDove>();
	req_dove->base_thought = DoveParrent::kReset;
	for (auto chart_iter : charts_)
		chart_iter.second->PostDove(req_dove);

	if(max_order > 0)
		window_->SetMaxFFtOrder(max_order);

	
	return true;
}

void scope_analyzer::ScopeAnalyzer::SetNewFftOrder(int need_order)
{
	auto arks = GetSourceArks();
	if (arks.empty()) return;

	n_fft_ = 1 << need_order;
	{
		auto req_dove = std::make_shared<spectral_viewer::SpectralDove>();
		req_dove->base_thought = DoveParrent::kSpecialThought;
		req_dove->special_thought = spectral_viewer::SpectralDove::kSetFFtOrder;
		req_dove->fft_order_ = log2(n_fft_.load());
		for (auto chart_iter : charts_) 
			chart_iter.second->PostDove(req_dove);

	}
	if (selection_time_bounds_.delta() == 0) return;
	auto file_src_ = arks.front();
	auto req_dove = std::make_shared<sdr_source::SdrDove>();
	req_dove->special_thought = sdr_source::SdrDove::kSetChunkSize;
	req_dove->target_ark = shared_from_this();	
	req_dove->setup.emplace()->chunk_size = n_fft_.load();
	if (!file_src_->PostDove(req_dove))
	{
		QMessageBox::warning(nullptr, "Cannot Send Data", "Do something with DPX or file source, or...");
		return;
	}


	return;
}

void scope_analyzer::ScopeAnalyzer::SendDemodInitialise()
{
	// Единая точка инициализации демодуляторов: встроенный график созвездия и
	// все CCM-демодуляторы, подключённые командной связью. Раньше то же самое
	// делала отдельная функция SetDemodParam (дублировала это сообщение).
	const auto send_initialise = [this](const aqua::ArkSptr& demod) {
		if (!demod) return;
		auto demod_dove = std::make_shared<demodulator::DemodulatorDove>(demodulator::DemodulatorDove::kInitialise);
		demod_dove->carrier_hz = estimator_.GetCarrierHz();
		demod_dove->symbol_rate_hz = estimator_.GetSymbolRateHz();
		demod->PostDove(demod_dove);
	};

	const auto demod = charts_.find(analz_chart_type::kConstellation);
	if (demod != charts_.end())
		send_initialise(demod->second);

	for (const auto& cmd_ark : GetCmdArks()) {
		if (cmd_ark && cmd_ark->GetType().type == aqua::kCcmDemodulator)
			send_initialise(cmd_ark);
	}
}

