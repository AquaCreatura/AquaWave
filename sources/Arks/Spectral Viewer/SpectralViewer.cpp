#include "Utilities/aqua_log.h"
#include "SpectralViewer.h"

#include "Elements/DPX Spectrum/SpectrumDPX.h"
#include "Elements/Static SPG/Spectrogram.h"
#include "Scheme/ShipBuilder.h"
#include "special_defs/file_souce_defs.h"
#include "special_defs/file_writer_defs.h"

#include <qdebug.h>
#include <qmessagebox.h>

#include <utility>

using namespace spectral_viewer;
using namespace aqua_gui;

// Конструктор: Инициализирует компонент для отрисовки спектра.
// parrent: Указатель на родительский QWidget.
SpectralViewer::SpectralViewer()
{
	selection_holder_ = std::make_shared<aqua_gui::SelectionHolder>();
    window_ = new SpectralViewerWindow;
	{
		spectrum_ = std::make_shared<dpx_core::SpectrumDpx>(dpx_core::kDpxChartType::kFFT); // Создание компонента для спектрального графика.
		spg_ = std::make_shared<spg_core::StaticSpg>(); // Создание компонента для спектрограммы.
		ShipBuilder		ship_builder;
		scoper_ = ship_builder.BuildNewShip(aqua::kScopeAnalyser).ark;

		auto req_dove = std::make_shared<SpectralDove>(SpectralDove::kSetSelectionHolder);
		req_dove->sel_holder = selection_holder_;
		spectrum_->PostDove(req_dove);
		spg_->PostDove(req_dove);

		auto dpx_window		= ShipBuilder::GetWindow(spectrum_);
		auto spg_window		= ShipBuilder::GetWindow(spg_);
		auto scoper_window	= ShipBuilder::GetWindow(scoper_);

		window_->AddWindow(SpectralViewerWindow::ChartType::kDpxSpectrum, dpx_window, spectrum_.get());
		window_->AddWindow(SpectralViewerWindow::ChartType::kStaticSpg, spg_window, spg_.get());
		window_->AddWindow(SpectralViewerWindow::ChartType::kAnalyzer, scoper_window, scoper_.get());

		for (const auto& window : { dpx_window, spg_window }) {
			if (QPointer<ChartInterface> derivedPtr = qobject_cast<ChartInterface*>(window.data())) {
				connect(derivedPtr, &ChartInterface::SelectionIsReady, this, &SpectralViewer::OnSelectionIsReady);
			}
		}
	}
	
	connect(window_, &SpectralViewerWindow::FftChangeNeed, this, &SpectralViewer::SetNewFftOrder);
	connect(window_, &SpectralViewerWindow::RecordSelectionNeed, this, &SpectralViewer::StartSelectionRecord);
}

SpectralViewer::~SpectralViewer()
{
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


// Отправляет данные для обработки спектра и отображения.
// data_info: Структура с входными данными и информацией о частоте.
bool SpectralViewer::SendData(aqua::DataInfo const & data_info)
{
    // Если входные данные пусты, выходим.
    if(data_info.data_vec.empty()) return true;
	//tiler_->SendData	(data_info);
	spectrum_->SendData	(data_info);
    return true; // Успех.
}

// Обрабатывает сообщения "Dove".
// sent_dove: Умный указатель на сообщение Dove.
bool SpectralViewer::PostDove(aqua::DoveSptr const & sent_dove)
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
        if (!aqua::IsSignalSource(target_val->GetType()))
            throw std::logic_error("Only signal sources are able to connect!");
		ShipBuilder::Bind_SrcSink(target_val, scoper_);
		ShipBuilder::Bind_SrcSink(shared_from_this(), scoper_);
        src_info_.ark = target_val;
		//Определяем командное соединение
		{
			aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kAddSource);
			req_dove->target_ark = target_val;
			spg_->PostDove(req_dove);
			spectrum_->PostDove(req_dove);
			
		}
    }
	if (base_thought == aqua::DoveParrent::DoveThought::kAddCmd)
	{
		if(target_val->GetArkType() == ArkType::kCcmDemodulator)
			ShipBuilder::Bind_Cmd(scoper_, target_val);		
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kActivate)
	{
		aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kActivate);
		window_->ActivateCur(true);
		
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kDeactivate)
	{
		aqua::DoveSptr req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kDeactivate);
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

    //
    if(base_thought == aqua::DoveParrent::DoveThought::kReset)
    {
        return Reload();
    }

    // Передаём сообщение базовому классу для дальнейшей обработки.
    return ArkBase::PostDove(sent_dove);
}



ArkType SpectralViewer::GetArkType() const
{
    return ArkType::kSpectralViewer;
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
    return { aqua::ArkCategory::kAnalyzer, GetArkType() };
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
	if (file_dove->file_descr->count_of_samples < 32) {
		AQUA_LOG_WARN(ark) << "Spectral Viewer: Can not write samples! \n";
		return false;
	}
	src_info_.descr = *file_dove->file_descr; //Slices down to the interface part
	const int max_order = std::min(log2(file_dove->file_descr->count_of_samples), 21.);
	window_->SetMaxFFtOrder(max_order);
	
	{
		auto reset_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::DoveThought::kReset);
		spg_->PostDove(reset_dove);
		spectrum_->PostDove(reset_dove);
	}

	{
		// Generic request: kInitiate means "stream the active range", which the
		// file source resolves itself (via this viewer's current selection).
		using namespace sdr_source;
		auto req_dove = std::make_shared<SdrDove>(SdrDove::kInitiate);
		req_dove->target_ark = shared_from_this();
		req_dove->setup.emplace();
		req_dove->setup->chunk_size = std::max(16i64, n_fft_.load());
		req_dove->setup->carrier_hz = src_info_.descr.carrier_hz;
		req_dove->setup->banwidth_hz = src_info_.descr.samplerate_hz * src_info_.descr.bw_ratio_;
		req_dove->setup->samplerate_hz = src_info_.descr.samplerate_hz;
		if (!file_src->PostDove(req_dove)) {
			QMessageBox::warning(nullptr, "Cannot Send Data", "Do something with DPX or file source, or...");
		}
	}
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
		if (front_iter->GetArkType() == aqua::kSelectionWriter) {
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


