#include "Utilities/aqua_log.h"
#include "Utilities/StatusCenter.h"
#include "SelectionWriter.h"

#include "Arks/Interfaces/special_defs/file_souce_defs.h"
#include "Arks/Interfaces/special_defs/sdr_source_defs.h"
#include "Arks/Interfaces/special_defs/file_writer_defs.h"
#include "Scheme/ArkRegistry.h"
#include "Utilities/parse_tools.h"

#include <qdebug.h>
#include <qfile.h>
#include <qmessagebox.h>

constexpr int c_expr_read_chunk_size_ = 32;
file_writer::SelectionWriter::SelectionWriter()
{
	connect(&window_, &SelectionWriterWindow::StartNeed, this, &SelectionWriter::StartRecording);
	connect(&window_, &SelectionWriterWindow::StopNeed, this, &SelectionWriter::StopRecording);
	connect(&window_, &SelectionWriterWindow::IsStarted, [this]()->bool {return is_started_.load(); });


	{ //Таймер
		connect(&stop_timer_, &QTimer::timeout,this, &SelectionWriter::OnStopTimerEvent);
		stop_timer_.setInterval(interval_stop_msec_);
		stop_timer_.setSingleShot(true);
	}
}
file_writer::SelectionWriter::~SelectionWriter()
{
	// If the node is torn down mid-recording, close the file and release the
	// stream now rather than relying on member destruction order (prompt 9:
	// "после остановки должны быть закрыты файлы и освобождены ресурсы").
	if (is_started_.exchange(false))
	{
		stop_timer_.stop();
		writer_.ReleaseFile();
		AQUA_STATUS(SelectionWriter, "Selection Writer destroyed while recording - file closed");
	}
	AQUA_LOG_DEBUG(ark) << " destroyed! \n";
}

bool file_writer::SelectionWriter::SendData(aqua::DataInfo const & data_info) //Вызывается асинхронно не в потоке GUI
{
	{
		std::vector<Ipp32fc>& passed_32fc = (std::vector<Ipp32fc>&)data_info.data_vec;
		casted_16sc_.resize(passed_32fc.size());
		ippsConvert_32f16s_Sfs((Ipp32f*)passed_32fc.data(), (Ipp16s*)casted_16sc_.data(), casted_16sc_.size() * 2, IppRoundMode::ippRndNear, 0);
		if (!writer_.WriteData((std::vector<uint8_t>&)casted_16sc_))
		{
			window_.Stop();
			return false;
		}
	}
	if (status_update_timer_.elapsed() > 0) {
		// In SDR mode the stream is open-ended: there is no file-relative
		// progress to show, only the bytes written so far.
		const double passed_ratio = sdr_source_ ? -1.0 : data_info.time_point;
		QMetaObject::invokeMethod(&window_, [=]() {
			if (passed_ratio >= 0.)
				window_.UpdateProgressRatio(passed_ratio);
			window_.UpdateBytesWritten(writer_.GetCurSizeBytes());
		}, Qt::QueuedConnection);
		status_update_timer_.start();
	}

	return true;
}

bool file_writer::SelectionWriter::PostDove(aqua::DoveSptr const & sent_dove)
{
	auto target_val = sent_dove->target_ark;
	auto base_thought = sent_dove->base_thought;

	if (base_thought == aqua::DoveParrent::DoveThought::kAddSource)
	{
		// Any signal source qualifies: a plain file source or an SDR imitator.
		if (aqua::IsSignalSource(target_val->GetType()))
		{
			src_info_.ark = target_val;
			// Category-based: any SDR receiver (built-in imitator or DLL) records
			// continuously; a plain file source keeps the finite progress bar.
			sdr_source_ = aqua::IsSdrSource(target_val->GetType());
		}
	}
	if (base_thought == aqua::DoveParrent::DoveThought::kReset)
	{
		UpdateSource();
	}
	if (base_thought & aqua::DoveParrent::DoveThought::kSpecialThought) {
		const auto special_thought = sent_dove->special_thought;
		if (auto fw_dove = std::dynamic_pointer_cast<FileWriterDove>(sent_dove)) {

			if (special_thought & file_writer::FileWriterDove::SpecThought::kRecordSelection) {
				return InitSelectionRecord(fw_dove->freq_bounds_hz,fw_dove->file_bounds_ratio);
			}
		};
	}
	return ArkBase::PostDove(sent_dove);
}

aqua::ArkInfo file_writer::SelectionWriter::StaticArkInfo()
{
	aqua::ArkInfo info;
	info.type = { aqua::ArkCategory::kSink, aqua::kSelectionWriter };
	info.key = "selection_writer";
	info.title = "Selection Writer";
	info.icon_path = "";
	info.ports = { 1, 0, 0 }; // consumes a stream, produces nothing
	return info;
}

aqua::ArkTypeDescr file_writer::SelectionWriter::GetType() const
{
	return { aqua::ArkCategory::kSink, aqua::kSelectionWriter };
}

void file_writer::SelectionWriter::RegisterArk(std::vector<scheme::ArkRegistration>& out)
{
	out.push_back({ aqua::kSelectionWriter, {
		&SelectionWriter::StaticArkInfo,
		[](QWidget*) { return scheme::MakeArk<SelectionWriter>(); },
		scheme::ShipPresentation::kNone } });
}

aqua::ArkInfo file_writer::SelectionWriter::GetArkInfo() const
{
	return StaticArkInfo();
}

QJsonObject file_writer::SelectionWriter::GetSettings() const
{
	QJsonObject settings;
	const QString folder = window_.GetOutFolder();
	if (!folder.isEmpty())
		settings.insert(QStringLiteral("out_folder"), folder);
	return settings;
}

void file_writer::SelectionWriter::SetSettings(const QJsonObject& settings)
{
	window_.SetOutFolder(settings.value(QStringLiteral("out_folder")).toString());
}

void file_writer::SelectionWriter::UpdateSource()
{
	auto file_src = src_info_.ark.lock();

	if (!file_src) return;

	// The source may have switched identity (FileSource <-> SDR imitator) since
	// it was first bound; re-evaluate on every reset so recording uses the right
	// stream request and progress semantics. Category-based for DLL SDRs.
	sdr_source_ = aqua::IsSdrSource(file_src->GetType());

	auto parrent_dove = std::make_shared<aqua::DoveParrent>(aqua::DoveParrent::kGetDescription);
	if (!file_src->PostDove(parrent_dove) || !parrent_dove->description) {
		return;
	}
	src_info_.descr = *parrent_dove->description;
	return;
}

bool file_writer::SelectionWriter::InitSelectionRecord(aqua::Limits<double> freq_bounds_hz, aqua::Limits<double> time_bounds)
{
	time_bounds_ = time_bounds;
	selection_bound_hz_ = freq_bounds_hz;

	// A very narrow selection can round the bandwidth/rate to 0, which would make the
	// resampler degenerate (ratio 0) and divide supposed_samples by zero. Clamp to a
	// minimum of 1 Hz so even a tiny selection still records.
	const int64_t bandwidth_hz = std::max<int64_t>(1, static_cast<int64_t>(freq_bounds_hz.delta()));
	const int64_t samplerate_hz = std::max<int64_t>(1, static_cast<int64_t>(bandwidth_hz / src_info_.descr.bw_ratio_));
	window_.SetFreqparams(freq_bounds_hz.mid(), samplerate_hz, bandwidth_hz, src_info_.descr.bw_ratio_);
	window_.UpdateProgressRatio(0.);
	window_.UpdateBytesWritten(0);

	window_.exec();
	return true;
}

//folder_path может прийти в любом формате, в том числе и пустой, может с /,а может и с \\, может иметь в конце слэш, а может нет.
bool file_writer::SelectionWriter::StartRecording(const std::string folder_path)
{
	window_.UpdateProgressRatio(0.);
	window_.UpdateBytesWritten(0);

	// Open the output file BEFORE starting the source's async read. A small selection
	// can finish reading (and call SendData) before the writer is captured, which left
	// the recording empty ("did not contain any data"). The filename rate is the
	// selection's samplerate; the SDR branch refines work_samplerate_hz_ after.
	work_samplerate_hz_ = window_.GetSamplerateHz();
	if (!CaptureFile(folder_path))
		return false;

	{
		auto file_src = src_info_.ark.lock();
		if (sdr_source_)
		{
			// SDR: ask the imitator to stream its span continuously (sweep or a
			// single tuning). No file range, no auto-end.
			auto req_dove = std::make_shared<sdr_source::SdrDove>();
			req_dove->sender = shared_from_this();
			req_dove->special_thought = sdr_source::SdrDove::kInitiate;
			req_dove->target_ark = shared_from_this();
			req_dove->setup.emplace();
			req_dove->setup->chunk_size = c_expr_read_chunk_size_;
			req_dove->setup->carrier_hz = window_.GetCarrierHz();
			req_dove->setup->samplerate_hz = window_.GetSamplerateHz();
			req_dove->setup->banwidth_hz = window_.GetBandwidthHz();
			const int64_t requested_sr = req_dove->setup->samplerate_hz;
			if (!file_src->PostDove(req_dove))
			{
				QMessageBox::warning(nullptr, "Error", "Can not start recording");
				writer_.ReleaseFile();
				return false;
			}
			// Record at the rate the receiver ACTUALLY established: kInitiate wrote
			// the established values back into setup, so the file metadata is correct.
			work_samplerate_hz_ = req_dove->setup->samplerate_hz;
			AQUA_STATUS(SelectionWriter, QStringLiteral("SDR record: requested sr=%1 Hz, actual sr=%2 Hz")
				.arg(requested_sr).arg(work_samplerate_hz_));
		}
		else
		{
			// File sink is allowed the file-specific dove: one pass over the range.
			auto req_dove = std::make_shared<file_source::FileSrcDove>();
			req_dove->sender = shared_from_this();
			req_dove->special_thought = file_source::FileSrcDove::kInitiate | file_source::FileSrcDove::kAskChunksInRange;
			req_dove->target_ark = shared_from_this();

			req_dove->time_bounds = time_bounds_;

			req_dove->setup.emplace();
			auto& setup = req_dove->setup;
			setup->chunk_size = c_expr_read_chunk_size_;
			setup->carrier_hz = window_.GetCarrierHz();
			setup->samplerate_hz = window_.GetSamplerateHz();
			setup->banwidth_hz = window_.GetBandwidthHz();
			if (!file_src->PostDove(req_dove))
			{
				QMessageBox::warning(nullptr, "Error", "Can not start recording");
				writer_.ReleaseFile();
				return false;
			}
		}
	}



	is_started_ = true;
	status_update_timer_.start();
	// Reflect the recording mode in the UI + status line (prompt 9): an SDR stream
	// is open-ended (indeterminate bar, runs until STOP); a file pass is finite.
	QMetaObject::invokeMethod(&window_, [this]() {
		window_.SetContinuousMode(sdr_source_);
	}, Qt::QueuedConnection);
	AQUA_STATUS(SelectionWriter, sdr_source_
		? QStringLiteral("Recording SDR stream (continuous) -> %1")
			  .arg(QString::fromLocal8Bit(writer_.GetFilePath().c_str()))
		: QStringLiteral("Recording file selection -> %1")
			  .arg(QString::fromLocal8Bit(writer_.GetFilePath().c_str())));
	if (!sdr_source_)
		stop_timer_.start(); // file mode auto-stops at end of range; SDR runs until STOP
	return true;
}

bool file_writer::SelectionWriter::CaptureFile(const std::string folder_path)
{
	// 1. Normalize folder path (handle / vs \, trailing separator, empty case)
	std::string base_folder = folder_path;

	if (base_folder.empty()) {
		base_folder = ".";  // current directory
	}

	// Normalize separators to '/' (most cross-platform friendly)
	for (char& c : base_folder) {
		if (c == '\\') c = '/';
	}

	// Ensure trailing slash
	if (!base_folder.empty() && base_folder.back() != '/') {
		base_folder += '/';
	}

	// 2. Generate base filename
	auto time_string = aqua_parse_tools::gen_time_string();
	std::string file_name = aqua_parse_tools::generate_filename(
		window_.GetCarrierHz(),
		work_samplerate_hz_,
		time_string,
		"pcm"
	);

	// 3. Find unique filename with postfix if needed
	std::string file_full_path;
	std::string postfix = "";

	for (int i = 0; i < 3; ++i) {
		std::string candidate = base_folder + file_name;

		if (!postfix.empty()) {
			// Insert postfix before extension
			size_t dot_pos = candidate.find_last_of('.');
			if (dot_pos != std::string::npos) {
				candidate.insert(dot_pos, postfix);
			}
			else {
				candidate += postfix;
			}
		}

		if (!FsHelper::IsFileExist(candidate)) {
			file_full_path = std::move(candidate);
			break;
		}
		postfix += '_';
	}
	if (file_full_path.empty()) {
		return false;
	}
	if (!writer_.CaptureFile(file_full_path, true))
	{
		QMessageBox::warning(
			nullptr,
			tr("Error"),
			tr("Failed to create or open the file:\n\n%1")
			.arg(QString::fromLocal8Bit(file_full_path.c_str())));
		return false;
	}
	return true;
}

bool file_writer::SelectionWriter::StopRecording()
{
	is_started_ = false;
	stop_timer_.stop();

	QMetaObject::invokeMethod(&window_, [=]() {
		// A finite file pass ends at 100%; an SDR stream has no completion ratio,
		// so leave the bar where it is (the prompt asks not to fake a percentage).
		if (!sdr_source_)
			window_.UpdateProgressRatio(1.);
		window_.UpdateBytesWritten(writer_.GetCurSizeBytes());
	}, Qt::QueuedConnection);

	window_.close();

	const auto file_size = writer_.GetCurSizeBytes();
	const auto file_path = writer_.GetFilePath();

	writer_.ReleaseFile();

	AQUA_STATUS(SelectionWriter, QStringLiteral("Recording stopped: %1 MB written")
		.arg(file_size / 1.e6, 0, 'f', 2));

	if (file_size == 0)
	{
		QFile::remove(QString::fromLocal8Bit(file_path.c_str()));

		QMessageBox::information( nullptr, tr("Empty file"), tr("The recording did not contain any data.\n\n" "The empty file has been deleted."));
	}
	else
	{
		FileSavedDialog(file_path, file_size).exec();
	}

	return true;
}

void file_writer::SelectionWriter::OnStopTimerEvent()
{
	if (status_update_timer_.elapsed() > 300) { 
		window_.Stop();
	}
	else 
		stop_timer_.start();
}
