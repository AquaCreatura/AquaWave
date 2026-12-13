#include "AquaDemod.h"

#include "Interfaces/special_defs/demodulator_defs.h"
#include "Interfaces/special_defs/sdr_source_defs.h"
#include "Scheme/ArkRegistry.h"

#include <qmessagebox.h>
#include <QDebug>

#include <algorithm>
#include <cmath>

using namespace aqua;

namespace
{
	constexpr double kTwoPi = 2.0 * M_PI;
	// Размер блока, который источник отдаёт демодулятору за раз.
	constexpr int kDemodChunkSize = 4096;
}


demodulator::AquaDemod::AquaDemod(bool is_light_mode)
{
	window_ = new AquaDemodWindow(is_light_mode);

	// Начальный набор скоростей петель — оптимальный для текущей (начальной)
	// модуляции окна; далее окно само выставляет набор при смене модуляции.
	const aq_demod::DmdSliderStructure initial_setup =
		aq_demod::GetDefaultSliderSetup(window_->GetModulation().toUtf8().constData());
	window_->SetSpeedRanges(
		demodulator_.GetPllSpeedLimits(),
		demodulator_.GetTimingSpeedLimits(),
		demodulator_.GetEqualiserSpeedLimits(),
		initial_setup.pll,
		initial_setup.tll,
		initial_setup.eq_koeff);
	window_->SetRunningState(false);

	connect(window_, &AquaDemodWindow::DemodSettingsChanged, this, &AquaDemod::ApplyDemodSettings);
	connect(window_, &AquaDemodWindow::PllSpeedChanged, this, [this](double speed) {
		tbb::spin_mutex::scoped_lock scoped_locker(pipe_mutex_);
		demodulator_.SetPllSpeed(speed);
	});
	connect(window_, &AquaDemodWindow::TllSpeedChanged, this, [this](double speed) {
		tbb::spin_mutex::scoped_lock scoped_locker(pipe_mutex_);
		demodulator_.SetTimingSpeed(speed);
	});
	connect(window_, &AquaDemodWindow::EqSpeedChanged, this, [this](double speed) {
		tbb::spin_mutex::scoped_lock scoped_locker(pipe_mutex_);
		demodulator_.SetEqualiserSpeed(speed);
	});
	connect(window_, &AquaDemodWindow::EqAlgorithmChanged, this, [this](const QString& algorithm) {
		const QByteArray eq_alg = algorithm.toUtf8();
		tbb::spin_mutex::scoped_lock scoped_locker(pipe_mutex_);
		demodulator_.SetEqualiserAlgorithm(eq_alg.constData());
	});
	connect(window_, &AquaDemodWindow::RunToggled, this, [this](bool running) {
		if (running) {
			// Старт демодуляции: просим источник отдать выделенный диапазон.
			if (!StartDemodulation()) window_->SetRunningState(false);
		}
		else {
			StopDemodulation();
		}
	});
	// Сброс ФАПЧ, усиления, эквалайзера и т.п. — можно нажимать во время работы.
	connect(window_, &AquaDemodWindow::ResetRequested, this, [this]() {
		tbb::spin_mutex::scoped_lock scoped_locker(pipe_mutex_);
		demodulator_.Reset();
		if (window_) window_->ClearConstelData();
	});

	info_timer_.setInterval(200);
	info_timer_.callOnTimeout(this, &AquaDemod::UpdateEstimates);

	// Demodulate on a worker thread so the source reader is never throttled.
	data_queue_.Start([this](const aqua::DataInfo& info)
	{
		tbb::spin_mutex::scoped_lock scoped_locker(pipe_mutex_);
		if (!is_ready_ || !is_active_) return;
		auto& passed_iq = (std::vector<Ipp32fc>&)info.data_vec;
		demodulator_.SynchroniseIQ(passed_iq, synced_buffer_);
		if (synced_buffer_.empty()) return;
		if (window_) window_->PushConstelData(synced_buffer_);
	}, 16, QStringLiteral("Demodulator"), false);
}

demodulator::AquaDemod::~AquaDemod()
{
	data_queue_.Stop();
	info_timer_.stop();
	StopDemodulation();
}

bool demodulator::AquaDemod::SendData(aqua::DataInfo const & data_info)
{
	if (!is_active_) return false;
	if (data_info.data_vec.empty()) return true;

	// Hand off to the worker; the source thread returns immediately.
	data_queue_.Submit(data_info);
	return true;
}

bool demodulator::AquaDemod::PostDove(aqua::DoveSptr const & sent_dove)
{
	// Получаем целевое значение и "мысль" из сообщения.
	if (!sent_dove) throw std::invalid_argument("Not created message sent!");
	auto target_val = sent_dove->target_ark;
	auto base_thought = sent_dove->base_thought;

	if (base_thought & aqua::DoveParrent::DoveThought::kGetWindow)
	{
		sent_dove->show_widget = window_;
		return true; // Запрос обработан.
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kAddSource)
	{
		src_info_.ark = target_val;
		Reload();
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kStop)
	{
		StopDemodulation();
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kReset)
	{
		return Reload();
	}
	// Демодуляция управляется кнопкой Start/Stop, а не активацией вкладки:
	// kActivate/kDeactivate только показывают/скрывают окно и не трогают поток.
	if (base_thought & aqua::DoveParrent::DoveThought::kSpecialThought) {
		const auto special_thought = sent_dove->special_thought;
		if (auto demod_dove = std::dynamic_pointer_cast<demodulator::DemodulatorDove>(sent_dove)) {
			// Параметры из гармонического анализатора применяются только до
			// запуска: во время демодуляции управляет кнопка Start/Stop.
			if ((special_thought & demodulator::DemodulatorDove::kInitialise) && !is_active_) {
				if (demod_dove->carrier_hz && demod_dove->symbol_rate_hz && window_) {
					window_->SetFreqParams(demod_dove->carrier_hz, demod_dove->symbol_rate_hz);
					ApplyDemodSettings();
				}
			}
		};
	}
	// Передаём сообщение базовому классу для дальнейшей обработки.
	return ArkBase::PostDove(sent_dove);
}

aqua::ArkInfo demodulator::AquaDemod::StaticArkInfo()
{
	aqua::ArkInfo info;
	info.type = { aqua::ArkCategory::kDemodulator, aqua::kCcmDemodulator };
	info.key = "demodulator";
	info.title = "Demodulator";
	info.icon_path = ":/buttons/button_images/ccm_demod.png";
	info.ports = { 1, 0, 1 };
	return info;
}

aqua::ArkTypeDescr demodulator::AquaDemod::GetType() const
{
	return { aqua::ArkCategory::kDemodulator, aqua::kCcmDemodulator };
}

void demodulator::AquaDemod::RegisterArk(std::vector<scheme::ArkRegistration>& out)
{
	out.push_back({ aqua::kCcmDemodulator, {
		&AquaDemod::StaticArkInfo,
		[](QWidget*) { return scheme::MakeArk<AquaDemod>(); },
		scheme::ShipPresentation::kWindow } });
}

aqua::ArkInfo demodulator::AquaDemod::GetArkInfo() const
{
	return StaticArkInfo();
}

bool demodulator::AquaDemod::Reload()
{
	auto source_ark = src_info_.ark.lock();
	if (!source_ark) return true;

	auto req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kGetDescription);
	if (!source_ark->PostDove(req_dove) || !req_dove->description) {
		return false;
	}
	src_info_.descr = *req_dove->description;

	ApplyDemodSettings();
	return true;
}

void demodulator::AquaDemod::ApplyDemodSettings()
{
	tbb::spin_mutex::scoped_lock scoped_locker(pipe_mutex_);
	RebuildPipeline();
}

void demodulator::AquaDemod::RebuildPipeline()
{
	is_ready_ = false;
	if (window_) window_->ClearConstelData();
	if (!window_) return;


	auto qstr_mod = window_->GetModulation().toUtf8();
	modulation_ = std::string(qstr_mod.constData(), qstr_mod.size());
	carrier_hz_ = window_->GetCarrierHz();
	symbol_rate_hz_ = window_->GetSymbolRateHz();

	if (symbol_rate_hz_ <= 0.0) return;

	if (!demodulator_.Init(modulation_.c_str(), upsample_koeff_)) return;
	// Пивоты созвездия: по ним масштабируется график и рисуются маркеры,
	// вместо пересчёта максимума по каждой порции данных.
	window_->SetConstelPivots		(aq_demod::CalculateModulationPivots(modulation_.c_str()));
	demodulator_.SetPllSpeed		(window_->GetPllSpeed());
	demodulator_.SetTimingSpeed		(window_->GetTllSpeed());
	demodulator_.SetEqualiserSpeed	(window_->GetEqSpeed());
	{
		const QByteArray eq_alg = window_->GetEqAlgorithm().toUtf8();
		demodulator_.SetEqualiserAlgorithm(eq_alg.constData());
	}

	// Постоянную составляющую убирает сам демодулятор сглаженной оценкой DC
	// (ContinuousDemodulator::RemoveDc): вычитание среднего по короткому блоку
	// (pipes::DcRemovePipe) давало блочный артефакт и теряло ~1.5 дБ SNR.
	// Отдельные преобразования в тракте демодуляции не нужны.

	is_ready_ = true;
}

bool demodulator::AquaDemod::StartDemodulation()
{
	auto source_ark = src_info_.ark.lock();
	if (!source_ark) return false;

	// Пересобираем тракт под текущие параметры окна и убеждаемся,
	// что демодулятор инициализирован (нужны несущая и символьная скорость).
	ApplyDemodSettings();
	bool ready = false;
	{
		tbb::spin_mutex::scoped_lock scoped_locker(pipe_mutex_);
		ready = is_ready_;
		if (ready) synced_buffer_.clear();
	}
	if (!ready) {
		QMessageBox::warning(nullptr, "Cannot Start Demodulation",
			"Set the carrier, symbol rate and modulation first.");
		return false;
	}
	if (window_) window_->ClearConstelData();

	// Аналогично ScopeAnalyser: просим источник начать циклическую отдачу
	// выделенного диапазона. Полоса берётся по символьной скорости, а ЧД —
	// так, чтобы демодулятор получал upsample отсчётов на символ.
	self_wptr_ = shared_from_this();
	// Generic source request: kInitiate means "stream the active range", which
	// the file source resolves from the Spectral Viewer. The demodulator never
	// deals with file ranges.
	auto req_dove = std::make_shared<sdr_source::SdrDove>(sdr_source::SdrDove::kInitiate);
	req_dove->target_ark = self_wptr_.lock();
	req_dove->setup.emplace();
	auto& setup = req_dove->setup;
	setup->carrier_hz    = static_cast<int64_t>(std::llround(carrier_hz_));
	setup->samplerate_hz = static_cast<int64_t>(std::llround(symbol_rate_hz_ * upsample_koeff_));
	setup->banwidth_hz   = static_cast<int64_t>(std::llround(symbol_rate_hz_));
	setup->chunk_size    = kDemodChunkSize;

	// Включаем приём до старта читателя, чтобы не потерять первые блоки.
	is_active_ = true;
	info_timer_.start();
	if (!source_ark->PostDove(req_dove)) {
		is_active_ = false;
		info_timer_.stop();
		QMessageBox::warning(nullptr, "Cannot Start Demodulation",
			"Check the source and demodulation parameters (carrier, symbol rate).");
		return false;
	}
	// Adapt to the rate the receiver ACTUALLY established (it may decimate from
	// its clock): kInitiate wrote the established values back into setup. The
	// samples-per-symbol must follow the real output rate, otherwise the timing
	// loop is mismatched. Re-init with the effective integer upsample.
	if (req_dove->setup && symbol_rate_hz_ > 0.0) {
		const int64_t act_sr = req_dove->setup->samplerate_hz;
		const int eff_up = static_cast<int>(std::llround(act_sr / symbol_rate_hz_));
		if (eff_up >= 1 && eff_up != upsample_koeff_) {
			tbb::spin_mutex::scoped_lock scoped_locker(pipe_mutex_);
			demodulator_.Init(modulation_.c_str(), eff_up);
			qInfo().noquote() << QStringLiteral("Demodulator adapted to actual source rate %1 Hz: samples/symbol=%2 (requested %3)")
				.arg(act_sr).arg(eff_up).arg(upsample_koeff_);
		}
		else if (eff_up < 1) {
			qWarning().noquote() << QStringLiteral("Demodulator: receiver rate %1 Hz is below the symbol rate %2 Hz - cannot demodulate")
				.arg(act_sr).arg(symbol_rate_hz_);
		}
	}
	return true;
}


void demodulator::AquaDemod::StopDemodulation()
{
	is_active_ = false;
	info_timer_.stop();

	// Останавливаем только свой читатель у источника. Во время разрушения
	// объекта self_wptr_ уже истёк, поэтому обращение к shared_from_this()
	// здесь не используется.
	if (auto self = self_wptr_.lock()) {
		if (auto source_ark = src_info_.ark.lock()) {
			auto req_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kStop);
			req_dove->target_ark = self;
			source_ark->PostDove(req_dove);
		}
	}

	if (window_) window_->ClearConstelData();
}

void demodulator::AquaDemod::UpdateEstimates()
{
	tbb::spin_mutex::scoped_lock scoped_locker(pipe_mutex_);
	if (!is_ready_ || !window_) return;

	const double ratio = demodulator_.GetSymbolRateRatio();
	const double symbol_rate_est = (ratio > 1.e-6) ? symbol_rate_hz_ / ratio : symbol_rate_hz_;
	const double freq_offset_hz = demodulator_.GetFreqOffset() / kTwoPi * symbol_rate_hz_;

	window_->UpdateEstimates(demodulator_.GetLastSNR(), freq_offset_hz, symbol_rate_est);
}
