#include "Utilities/aqua_log.h"
#include "Spectrogram.h"

#include "special_defs/file_souce_defs.h"
#include "special_defs/spectral_viewer_defs.h"

#include <ippvm.h>
#include <qdebug.h>

using namespace spg_core; // Используем пространство имён dpx_core
using namespace pipes;
// Конструктор: Инициализирует компонент для отрисовки спектра.
// parrent: Указатель на родительский QWidget.
StaticSpg::StaticSpg(QWidget * parrent) : 
    spg_drawer_(new spg_core::ChartSPG()),
    requester_(spg_drawer_->GetTiler(), spg_drawer_->GetScaleInfo())
{
	{
		pipe_line_.AddNextPipe(std::make_shared<FFtPipe>());
		pipe_line_.AddNextPipe(std::make_shared<PowerToDbPipe>());
	}
}

spg_core::StaticSpg::~StaticSpg()
{
    AQUA_LOG_DEBUG(ark) << " destroyed! \n";
	// Останавливаем рабочий поток до того, как график (и его tiler) будет уничтожен.
	requester_.Stop();
}

// Отправляет данные для обработки спектра и отображения.
// data_info: Структура с входными данными и информацией о частоте.
bool StaticSpg::SendData(aqua::DataInfo const & data_info)
{
    // Если входные данные пусты, выходим.
    if(data_info.data_vec.empty()) return true;

    // График мог быть уже уничтожен (например, во время закрытия).
    if(!spg_drawer_) return true;

    // Ссылки на информацию о частоте и входные комплексные данные.
    auto &freq_info  = data_info.freq_info_;
    auto &passed_data = (std::vector<Ipp32fc>&)data_info.data_vec; // Приведение типа.

	pipe_line_.Process(passed_data);
    
    // Определяем границы частотного диапазона для отображения.
    Limits<double> freq_bounds = {freq_info.carrier_hz - freq_info.samplerate_hz / 2.,
                                   freq_info.carrier_hz + freq_info.samplerate_hz / 2.};
    
    // Отправляем вычисленные магнитуды и частотные границы в отрисовщик.
    draw_data draw_data;
    draw_data.freq_bounds = freq_bounds / freq_divider_;
    draw_data.time_pos    = data_info.time_point;
	draw_data.data	      = pipe_line_.meta->float_data;
    spg_drawer_->PushData(draw_data);
    
    return true; // Успех.
}

// Обрабатывает сообщения "Dove".
// sent_dove: Умный указатель на сообщение Dove.
bool StaticSpg::PostDove(aqua::DoveSptr const & sent_dove)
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
        if (spg_drawer_)
            sent_dove->show_widget = spg_drawer_;
        return true; // Запрос обработан.
    }
    // Передаём сообщение базовому классу для дальнейшей обработки.
    if(base_thought & DoveParrent::DoveThought::kAddSource)
    {
        src_info_.ark = target_val;
    }
    if (base_thought & aqua::DoveParrent::DoveThought::kReset)
    {
        Reload();
    }
	if (base_thought & aqua::DoveParrent::DoveThought::kStop)
	{
		// Останавливаем рабочий поток по запросу владельца (перед уничтожением графика).
		requester_.Stop();
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kActivate)
	{
		if (spg_drawer_)
			spg_drawer_->ActivateChart(true);
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kDeactivate)
	{
		if (spg_drawer_)
			spg_drawer_->ActivateChart(false);
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kSpecialThought) {
		const auto special_thought = sent_dove->special_thought;
		if (auto spectral_dove = std::dynamic_pointer_cast<spectral_viewer::SpectralDove>(sent_dove)) {
			if (special_thought & spectral_viewer::SpectralDove::kSetFFtOrder) {
				if (spg_drawer_)
					spg_drawer_->SetFftOrder(*spectral_dove->fft_order_);
			}
			if (special_thought & spectral_viewer::SpectralDove::kSetSelectionHolder) {
				selection_holder_ = *spectral_dove->sel_holder;	
				if (spg_drawer_)
					spg_drawer_->SetSelectionHolder(selection_holder_);
			}
		};

	}
    return ArkBase::PostDove(sent_dove);
}

aqua::ArkTypeDescr spg_core::StaticSpg::GetType() const
{
    return { aqua::ArkCategory::kElement, aqua::ArkType::kStaticSpg };
}

bool spg_core::StaticSpg::Reload()
{
    if(!spg_drawer_) return false;

    auto file_src = src_info_.ark.lock();
    if(!file_src) 
    {
        return true;
    }
    requester_.Initialise(file_src, this->shared_from_this());

	auto req_dove = std::make_shared<file_source::FileSrcDove>(file_source::FileSrcDove::kGetFileDescription);
    if (!file_src->PostDove(req_dove) || !req_dove->file_descr) {
        return false;
    }
    src_info_.descr = (*req_dove->file_descr); //Slices down to the interface part
	Limits<double> new_hor_bounds = { 0., std::max(1.,double(req_dove->file_descr->count_of_samples)) };
	if (1) {
		spg_drawer_->ClearData();
		spg_drawer_->SetHorizontalMinMaxBounds(new_hor_bounds);
		{
			Limits<double> bounds_hz = {
				double(src_info_.descr.carrier_hz) - src_info_.descr.samplerate_hz / 2.,
				double(src_info_.descr.carrier_hz) + src_info_.descr.samplerate_hz / 2.
			};
			freq_divider_ = 1.e6;

			bounds_hz = bounds_hz / freq_divider_;
			spg_drawer_->SetVerticalMinMaxBounds(bounds_hz);
			spg_drawer_->SetVerticalSuffix("MHz");
		}
	}
    
    return true;
}
