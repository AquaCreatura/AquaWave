#include "Utilities/aqua_log.h"
#include "Utilities/StatusCenter.h"
#include "FileSource.h"

#include "Arks/Interfaces/special_defs/spectral_viewer_defs.h"
#include "Database/AquaDatabase.h"
#include "Scheme/ArkRegistry.h"

#include <qdebug.h>
#include <QFileInfo>

using namespace file_source;
using namespace aqua;
// ========================================== FileSourceArk =================================
constexpr double bw_filter_koeff_c_expr = 0.9;

file_source::FileSourceArk::FileSourceArk(QWidget * main_window) :
	listener_man_(descr_),  // Инициализация менеджера с параметрами файла
	qmain_window_(main_window)
{
	dialog_ = new FileSourceDialog;  // Создание диалогового окна
    dialog_->setStyleSheet(qmain_window_->styleSheet());

	// A brand new source starts from the last file the user opened successfully,
	// so it does not have to be picked again every time.
	const QString last_file = aqua::AquaDatabase::Instance().GetLastSuccessFilePath();
	if (!last_file.isEmpty())
		dialog_->InitFromFileName(last_file);

	connect(dialog_, &FileSourceDialog::UpdateSourceNeed, this, &FileSourceArk::UpdateSource);
	UpdateSource();
}

file_source::FileSourceArk::~FileSourceArk()
{
	listener_man_.StopAllReaders();
    AQUA_LOG_DEBUG(ark) << " destroyed! \n";
}

// Обработчик сообщений (Dove - "голубь" как сообщение)
bool file_source::FileSourceArk::PostDove(aqua::DoveSptr const& sent_dove)
{
    if (!sent_dove)
        throw std::invalid_argument("empty dove sent!");
    const auto &target_ark = sent_dove->target_ark ? sent_dove->target_ark: sent_dove->sender;
    const auto parrent_type = sent_dove->base_thought;
    
    // Обработка базовых команд
    if (parrent_type & aqua::DoveParrent::kAddSink)
    {
        aqua::DoveSptr message   = std::make_shared<aqua::DoveParrent>();
        message->base_thought       = DoveParrent::kReset;
        target_ark->PostDove(message);
        return ArkBase::PostDove(sent_dove);
    }
    if (parrent_type & aqua::DoveParrent::kStop)
    {
        if(sent_dove->target_ark)
            listener_man_.DeleteReader(sent_dove->target_ark);
        else
        listener_man_.StopAllReaders(); 
    }
    if (parrent_type & aqua::DoveParrent::kRemoveSink)
    {
        listener_man_.DeleteReader(sent_dove->target_ark);
        return ArkBase::PostDove(sent_dove);
    }

    // Запрос диалогового окна
    if (parrent_type & aqua::DoveParrent::kGetWindow)
    {
        sent_dove->show_widget = dialog_;  // Возвращаем указатель на диалог
    }
    
	if (parrent_type & DoveParrent::kGetDescription)
	{
		if (descr_.file_name_.isEmpty() || descr_.count_of_samples == 0) return false;
		sent_dove->description = descr_; //Slices down to the interface-level description
	}
    // Обработка специализированных команд источника. Обычные ноды шлют
    // обобщённый sdr_source::SdrDove: для них kInitiate == "читать активный
    // диапазон" (loop), а сам диапазон файловый источник уточняет у Spectral
    // Viewer. Файловые тонкости — только через file_source::FileSrcDove.
    if (parrent_type & aqua::DoveParrent::kSpecialThought)
    {
        auto sdr_dove = std::dynamic_pointer_cast<sdr_source::SdrDove>(sent_dove);
        if (!sdr_dove)
            throw std::invalid_argument("wrong thought type!");

        const auto source_thought = sdr_dove->special_thought;
        auto file_dove = std::dynamic_pointer_cast<FileSrcDove>(sent_dove);

        // Полное описание файла (для тех, кому нужен count_of_samples и т.п.).
        if (file_dove && (source_thought & FileSrcDove::SpecThought::kGetFileDescription))
        {
            file_dove->file_descr = descr_;
        }

        // Инициализация читателя под запрошенную полосу.
        if (source_thought & sdr_source::SdrDove::kInitiate)
        {
            listener_man_.InitReader(target_ark, *sdr_dove->setup);
        }
        if (source_thought & sdr_source::SdrDove::kSetChunkSize)
        {
            listener_man_.UpdateChunkSize(target_ark, sdr_dove->setup->chunk_size);
        }

        // Тонкие чтения — только файловым доверенным нодам (спектрограмма,
        // файловый приёмник). В SDR-режиме они не применяются: там единственный
        // источник данных — непрерывный SDR-поток ниже.
        bool read_started = false;
        if (file_dove && !sdr_imitation_)
        {
            if (source_thought & FileSrcDove::SpecThought::kAskChunkAround)
            {
                listener_man_.StartReading(target_ark, { file_dove->position, file_dove->position }, ReadKind::kAround);
                read_started = true;
            }
            else if (source_thought & FileSrcDove::SpecThought::kAskChunksInRange)
            {
                listener_man_.StartReading(target_ark, file_dove->time_bounds, ReadKind::kSingleInRange);
                read_started = true;
            }
        }
        // SDR-imitation mode: the whole file span is treated as the tunable RF
        // range and blocks are swept across it. Only plain source requests
        // (sdr_source::SdrDove) start a sweep; the static spectrogram's
        // file-relative pull requests (FileSrcDove kAskChunk*) are meaningless
        // here and must be ignored, otherwise its requester floods the stream.
        if (!read_started && (source_thought & sdr_source::SdrDove::kInitiate) && sdr_imitation_ && !file_dove)
        {
            // sweep only when the requester asked for it (the viewer); recording
            // and demodulation pass sweep_mode=false and get a fixed tuning.
            listener_man_.StartSdrStream(target_ark, *sdr_dove->setup, sdr_dove->sweep_mode);
            read_started = true;
        }
        // По умолчанию kInitiate = циклическое чтение активного диапазона,
        // который файловый источник уточняет у Spectral Viewer (файловый режим).
        if (!read_started && (source_thought & sdr_source::SdrDove::kInitiate) && !sdr_imitation_)
        {
            listener_man_.StartReading(target_ark, ResolveTimeBounds(), ReadKind::kLoopInRange);
        }
    }
    return ArkBase::PostDove(sent_dove);
}

aqua::Limits<double> file_source::FileSourceArk::ResolveTimeBounds()
{
    // Ask every connected Spectral Viewer for its current time selection. If
    // none answers (no viewer / empty selection), fall back to the whole file.
    for (const auto& sink : GetSinkArks())
    {
        if (!sink || sink->GetType().type != aqua::kSpectralViewer)
            continue;

        auto dove = std::make_shared<spectral_viewer::SpectralDove>(
            spectral_viewer::SpectralDove::kAskSelection);
        try
        {
            if (sink->PostDove(dove) && dove->selection_ratio)
            {
                aqua::Limits<double> bounds = *dove->selection_ratio;
                if (bounds.delta() > 0.)
                    return bounds;
            }
        }
        catch (...)
        {
        }
    }
    return { 0., 1. };
}

aqua::ArkType file_source::FileSourceArk::CurrentType() const
{
    return sdr_imitation_ ? aqua::ArkType::kSdrImmitator : aqua::ArkType::kFileSource;
}

aqua::ArkInfo file_source::FileSourceArk::StaticArkInfo()
{
    aqua::ArkInfo info;
    info.type = { aqua::ArkCategory::kSource, aqua::kFileSource };
    info.key = "file_source";
    info.title = "File Source";
    info.icon_path = ":/buttons/button_images/graph.png";
    info.ports = { 0, 1, 0 }; // no inputs, one output, no commands
    return info;
}

aqua::ArkTypeDescr file_source::FileSourceArk::GetType() const
{
    return { aqua::ArkCategory::kSource, CurrentType() };
}

void file_source::FileSourceArk::RegisterArk()
{
    scheme::ArkRegistry::instance().Register(aqua::kFileSource, {
        &FileSourceArk::StaticArkInfo,
        [](QWidget* main) { return scheme::MakeArk<FileSourceArk>(main); },
        scheme::ShipPresentation::kDialog });
}

aqua::ArkInfo file_source::FileSourceArk::GetArkInfo() const
{
    if (!sdr_imitation_)
        return StaticArkInfo();

    aqua::ArkInfo info;
    info.type = { aqua::ArkCategory::kSource, aqua::kSdrImmitator };
    info.key = "sdr_imitator";
    info.title = "SDR Immitator";
    info.icon_path = ":/buttons/button_images/waterfall.png";
    info.ports = { 0, 1, 0 };
    return info;
}

void file_source::FileSourceArk::SetSdrImitatorMode(bool enabled)
{
    if (sdr_imitation_ == enabled)
        return;
    sdr_imitation_ = enabled;

    // The identity changed: stop everything that was streaming the old
    // identity, reset the consumers and let them re-initialize against the
    // new one (they re-request via kReset -> Reload()).
    listener_man_.StopAllReaders();

    aqua::DoveSptr message = std::make_shared<aqua::DoveParrent>();
    message->base_thought = aqua::DoveParrent::kReset;
    for (auto& out_ark : GetSinkArks())
    {
        try { out_ark->PostDove(message); }
        catch (...) {}
    }

    emit ArkInfoChanged();
    AQUA_STATUS(FileSource, enabled
        ? QStringLiteral("SDR receiver on (samplerate %1 Hz%2)")
              .arg(descr_.sdr_samplerate_hz)
              .arg(descr_.sdr_samplerate_hz > 0 && descr_.sdr_samplerate_hz < descr_.samplerate_hz
                       ? QStringLiteral(", sweeping") : QStringLiteral(", locked"))
        : QStringLiteral("Switched back to File Source"));
}

QJsonObject file_source::FileSourceArk::GetSettings() const
{
    QJsonObject settings;
    if (!descr_.file_name_.isEmpty())
        settings.insert(QStringLiteral("file_name"), descr_.file_name_);
    settings.insert(QStringLiteral("sdr_imitation"), descr_.sdr_imitation);
    settings.insert(QStringLiteral("sdr_samplerate_hz"), static_cast<qint64>(descr_.sdr_samplerate_hz));
    settings.insert(QStringLiteral("sweep_pause_msec"), static_cast<qint64>(descr_.sweep_pause_msec));
    return settings;
}

void file_source::FileSourceArk::SetSettings(const QJsonObject& settings)
{
    // Push the persisted SDR config into the dialog first so that the file-name
    // parse (which preserves SDR fields) carries it into descr_.
    dialog_->SetSdrConfig(
        settings.value(QStringLiteral("sdr_imitation")).toBool(),
        static_cast<int64_t>(settings.value(QStringLiteral("sdr_samplerate_hz")).toVariant().toLongLong()),
        settings.contains(QStringLiteral("sweep_pause_msec"))
            ? static_cast<int>(settings.value(QStringLiteral("sweep_pause_msec")).toInt(200))
            : 200);

    const QString file_name = settings.value(QStringLiteral("file_name")).toString();
    if (!file_name.isEmpty())
    {
        dialog_->InitFromFileName(file_name);
        UpdateSource();
    }
    else
    {
        // No file to load yet: still adopt the persisted SDR identity.
        descr_ = dialog_->GetFileInfo();
        SetSdrImitatorMode(descr_.sdr_imitation);
    }
}

void file_source::FileSourceArk::UpdateSource()
{
	listener_man_.StopAllReaders();
    this->descr_ = dialog_->GetFileInfo(); //Update descr, according ui
	descr_.bw_ratio_ = bw_filter_koeff_c_expr;

	// The dialog is the single source of truth for the SDR identity: adopting it
	// here swaps the node title/icon/type and re-negotiates the streams.
	SetSdrImitatorMode(descr_.sdr_imitation);

	qInfo().noquote() << QStringLiteral("FileSource updated: file=%1 fs=%2Hz samples=%3 sdr=%4 sdr_sr=%5Hz mode=%6")
		.arg(descr_.file_name_.isEmpty() ? QStringLiteral("<none>") : QFileInfo(descr_.file_name_).fileName())
		.arg(descr_.samplerate_hz)
		.arg(descr_.count_of_samples)
		.arg(descr_.sdr_imitation)
		.arg(descr_.sdr_samplerate_hz)
		.arg(!descr_.sdr_imitation ? QStringLiteral("file")
			: (descr_.sdr_samplerate_hz > 0 && descr_.sdr_samplerate_hz < descr_.samplerate_hz
				? QStringLiteral("SDR-sweep") : QStringLiteral("SDR-locked")));

	// Remember the file only once it resolved to a readable one, so a failed
	// attempt never overwrites the last good path.
	if (!descr_.file_name_.isEmpty() && descr_.count_of_samples > 0)
		aqua::AquaDatabase::Instance().SetLastSuccessFilePath(descr_.file_name_);

	//if (qmain_window_) qmain_window_->setWindowTitle(tr("[AquaWave v.2.3]   %1").arg(descr_.file_name_));
    //Reset out arks
    {
        auto out_fleet   = GetSinkArks();
        aqua::DoveSptr message   = std::make_shared<aqua::DoveParrent>();
        message->base_thought       = DoveParrent::kReset;
        for(auto &out_ark: out_fleet) out_ark->PostDove(message);
    }
}

// Отправка данных (не реализована)
bool file_source::FileSourceArk::SendData(aqua::DataInfo const& data_info)
{
    return false;
}
