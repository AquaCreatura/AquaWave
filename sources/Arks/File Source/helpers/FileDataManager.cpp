#include "FileDataManager.h"

#include "SweepManager.h"

#include "Utilities/Logger.h"
#include "Utilities/StatusCenter.h"

#include <QDebug>

#include <algorithm>
#include <chrono>
#include <thread>

using namespace file_source;

// Shared raw-block -> complex-float conversion used by every reading path.
void file_source::ConvertBlockToCplex(const FileSourceDescription& params,
                                      std::vector<uint8_t>& read_data,
                                      std::vector<Ipp32fc>& out_cplex)
{
    const size_t sample_size = GetSampleSize(params.data_type_);
    const size_t n = sample_size ? read_data.size() / sample_size : 0;
    out_cplex.resize(n);
    if (n == 0)
        return;
    switch (params.data_type_)
    {
    case IppDataType::ipp16sc:
        ippsConvert_16s32f(reinterpret_cast<Ipp16s*>(read_data.data()),
                           reinterpret_cast<Ipp32f*>(out_cplex.data()),
                           static_cast<int>(n) * 2);
        break;
    default:
        std::memcpy(out_cplex.data(), read_data.data(), n * sizeof(Ipp32fc));
        break;
    }
}

//=================================== FileDataManager Implementation =============================

// Конструктор: инициализирует параметры файла
file_source::FileDataManager::FileDataManager(const FileSourceDescription& params) : 
    params_(params)  // Инициализация константной ссылки на параметры
{
}

// Инициализация слушателя для конкретного ARK
void file_source::FileDataManager::InitReader(const aqua::ArkWptr& reader, InitParams &setup)
{
	auto& listener = listeners_.try_emplace(reader, reader, params_).first->second; // Создает или получает существующий listener
    listener.WaitProcess();             // Останавливает текущий процесс (если работает)
    listener.SetBaseParams(setup);		// Настраивает базовые параметры
}

void file_source::FileDataManager::UpdateChunkSize(const aqua::ArkWptr & reader, const int chunk_size)
{
	auto& listener = listeners_.find(reader)->second;
	listener.SetChunkSize(chunk_size);
}

void file_source::FileDataManager::StartReading(const aqua::ArkWptr & reader, Limits<double> time_bounds, const ReadKind read_kind)
{
	auto& listener = listeners_.try_emplace(reader, reader, params_).first->second;  // Получает listener (должен быть инициализирован)
	// Асинхронный запуск чтения
	switch (read_kind)
	{
	case ReadKind::kAround: // Запуск чтения вокруг позиции 
		listener.StartSingleAround(time_bounds.low);
		break;
	case ReadKind::kSingleInRange:
		listener.StartSingleInRange(time_bounds);
		break;
	case ReadKind::kLoopInRange:
		listener.StartLoopInRange(time_bounds);
		break;
	default:
		break;
	}
	
}

void file_source::FileDataManager::StartSdrStream(const aqua::ArkWptr& reader, const InitParams& setup, bool sweep)
{
	auto& listener = listeners_.try_emplace(reader, reader, params_).first->second;
	listener.StartSdrStream(setup, sweep);
}



// Удаление слушателя для указанного ARK
void file_source::FileDataManager::DeleteReader(const aqua::ArkWptr& reader)
{
    auto it = listeners_.find(reader);
    if(it == listeners_.end()) return;   // Выход, если listener не найден
    it->second.WaitProcessLocked();           // Остановка процесса перед удалением
    listeners_.erase(it);                // Удаление из map
}

void file_source::FileDataManager::StopAllReaders()
{
	for (auto &listener_iter : listeners_) {
		listener_iter.second.WaitProcessLocked();
	};
}

//=================================== FileDataListener Implementation ============================

// Конструктор: инициализирует weak_ptr на ARK и параметры файла
file_source::FileDataListener::FileDataListener(const aqua::ArkWptr& weak_ptr, const FileSourceDescription& params):
    target_ark_(weak_ptr),  // Инициализация ссылки на weak_ptr
    file_params_(params)         // Инициализация константной ссылки на параметры
{
	
}

// Установка базовых параметров (частота, sample rate)
void file_source::FileDataListener::SetBaseParams(InitParams &setup)
{
	tbb::spin_mutex::scoped_lock scoped_locker(init_mutex_);
    data_info_.freq_info_.carrier_hz = setup.carrier_hz;      // Установка несущей частоты
    data_info_.freq_info_.samplerate_hz = setup.samplerate_hz; // Установка частоты дискретизации

	resampler_.SetBaseParams(file_params_.carrier_hz, file_params_.samplerate_hz);
	resampler_.SetTargetParams(setup.carrier_hz, setup.samplerate_hz, setup.banwidth_hz);
	resample_ratio_ = setup.samplerate_hz / double(file_params_.samplerate_hz);
	SetChunkSize(setup.chunk_size);
}

void file_source::FileDataListener::SetChunkSize(const int chunk_size)
{
	send_block_size_ = chunk_size;
	if (resample_ratio_ < 1.) {
		const double supposed_size = send_block_size_ / resample_ratio_;
		int power2_read_size = std::min<int>(30, (std::floor(log2(supposed_size) + 1)));
		read_block_size_ = qBound<int64_t>(send_block_size_, 1 << power2_read_size, 1 << 30);
	}
	else {
		read_block_size_ = send_block_size_;
	}
}

// Остановка текущего асинхронного процесса
void file_source::FileDataListener::WaitProcess()
{
	state_ = kNeedStop;
    if(process_anchor_.valid()) 
        process_anchor_.get();  // Блокирует, пока поток не завершится
}

void file_source::FileDataListener::WaitProcessLocked()
{
	tbb::spin_mutex::scoped_lock scoped_locker(init_mutex_);
	WaitProcess();

}

// Асинхронный запуск чтения вокруг позиции
bool file_source::FileDataListener::StartSingleAround(const double pos_ratio)
{  
	tbb::spin_mutex::scoped_lock scoped_locker(init_mutex_);
    WaitProcess();
	state_ = ListenerState::kReadAround;  


	

    process_anchor_ = std::async(std::launch::async, 
                                &FileDataListener::ReadAroundProcess, 
                                this, 
                                pos_ratio, 
                                send_block_size_);


    return true;
}

bool file_source::FileDataListener::StartSingleInRange(const Limits<double>& time_bounds)
{
	tbb::spin_mutex::scoped_lock scoped_locker(init_mutex_);
	WaitProcess();
	state_ = kSingleReadInRange; 
	process_anchor_ = std::async(std::launch::async, &FileDataListener::ReadChunksInRangeProcess, this, time_bounds);
	return true;
}

bool file_source::FileDataListener::StartLoopInRange(const Limits<double>& time_bounds)
{
	tbb::spin_mutex::scoped_lock scoped_locker(init_mutex_);
	WaitProcess();
	state_ = kLoopReadInRange;  
	process_anchor_ = std::async(std::launch::async, &FileDataListener::LoopReadInRangeProcess, this, time_bounds);
	return true;
}

bool file_source::FileDataListener::StartSdrStream(const InitParams& setup, bool sweep)
{
	tbb::spin_mutex::scoped_lock scoped_locker(init_mutex_);
	WaitProcess();
	state_ = kReadCyclic;
	// std::async copies the InitParams, so a stack value is safe here.
	process_anchor_ = std::async(std::launch::async, &FileDataListener::SdrStreamProcess, this, setup, sweep);
	return true;
}

// Отправка подготовленных данных в ARK
void file_source::FileDataListener::SendPreparedData()
{
    auto locked_ark = target_ark_.lock();  // Попытка получить shared_ptr из weak_ptr
    if (!locked_ark)
        throw std::exception("ark doesn't exist - can not send data!");
    locked_ark->SendData(data_info_);  // Отправка данных
}

// Получение текущего состояния слушателя
const file_source::FileDataListener::ListenerState file_source::FileDataListener::GetState() const
{
    return state_;
}

void file_source::FileDataListener::ReadChunksInRangeProcess(const Limits<double>& time_bounds)
{
	const auto chunk_size = send_block_size_;
	const auto read_chunk_size  = read_block_size_;
	StreamReader reader;
	if (!reader.SetFileParams(file_params_))  // Настройка файлового читателя
	{
		state_ = kProcessStopped;  // Ошибка чтения
		return;
	}
	data_info_.time_point = 0.;
	reader.InitStartEndRatio(time_bounds);
	const double supposed_samples = (time_bounds.delta()) * file_params_.count_of_samples /
												file_params_.samplerate_hz * data_info_.freq_info_.samplerate_hz;


	std::vector<Ipp32fc> casted_vec(read_chunk_size);
	std::vector<Ipp32fc> chunk_to_send(chunk_size);
	std::vector<uint8_t> read_data;
	size_t chunk_pos = 0;
	int64_t samples_processed = 0;
	while (state_ != kNeedStop) {
		if (!reader.ReadStream(read_data, read_chunk_size))
			break;
		const bool is_last_block = (read_data.size() != 1 << int(log2(read_data.size())));
		
		ConvertBlockToCplex(file_params_, read_data, casted_vec);

		resampler_.ProcessBlock(casted_vec.data(), casted_vec.size());
		auto& processed_data = resampler_.GetProcessedData();
		size_t processed_idx = 0;
		while (processed_idx < processed_data.size()) {
			size_t remaining = chunk_size - chunk_pos;
			size_t to_copy = std::min(remaining, processed_data.size() - processed_idx);

			ippsCopy_32fc(processed_data.data() + processed_idx, chunk_to_send.data() + chunk_pos, to_copy);
			chunk_pos += to_copy;
			processed_idx += to_copy;
			
			samples_processed += to_copy;
			if (is_last_block)
				chunk_to_send.resize(chunk_pos);
			if (chunk_pos == chunk_to_send.size()) {
				data_info_.time_point = (samples_processed - chunk_size / 2) / supposed_samples;

				data_info_.data_vec.swap(reinterpret_cast<std::vector<uint8_t>&>(chunk_to_send));
				SendPreparedData();
				chunk_to_send.resize(chunk_size);
				chunk_pos = 0;
			}
		}
	}
	state_ = kNoProcess;  // Сброс состояния
}

void file_source::FileDataListener::LoopReadInRangeProcess(const Limits<double>& time_bounds)
{
	// Проверка на пустой диапазон
	if (time_bounds.delta() <= 0 || (send_block_size_ < 0))
	{
		state_ = kProcessStopped;
		return;
	}
	StreamReader reader;
	// Однократная настройка файлового читателя
	if (!reader.SetFileParams(file_params_))
	{
		state_ = kProcessStopped;
		return;
	}
	// Ожидаемое количество выходных отсчётов за один проход диапазона
	const double supposed_samples = (time_bounds.delta()) *
		file_params_.count_of_samples /
		file_params_.samplerate_hz *
		data_info_.freq_info_.samplerate_hz;
	
	auto send_chunk_size = send_block_size_;	
	auto read_chunk_size = read_block_size_;
	reader.InitStartEndRatio(time_bounds);
	std::vector<Ipp32fc> casted_vec(read_chunk_size);
	std::vector<Ipp32fc> chunk_to_send(send_chunk_size);
	std::vector<uint8_t> read_data;
	size_t chunk_pos = 0;               // текущая позиция в выходном чанке
	int64_t samples_processed = 0;      // общее число обработанных выходных отсчётов

	while (state_ != kNeedStop)
	{
		if (send_block_size_ != send_chunk_size) {
			send_chunk_size = send_block_size_;
			read_chunk_size = read_block_size_;

			casted_vec.resize(read_chunk_size);
			chunk_to_send.resize(send_chunk_size);

			chunk_pos = 0;               // текущая позиция в выходном чанке
			samples_processed = 0;      // общее число обработанных выходных отсчётов

			reader.InitStartEndRatio(time_bounds);
		}
		// Пытаемся прочитать очередной блок из файла
		if (!reader.ReadStream(read_data, read_chunk_size))
		{
			// Достигнут конец диапазона — переинициализируем читатель для нового прохода
			reader.InitStartEndRatio(time_bounds);
			// Пробуем прочитать снова; если опять неудача — фатальная ошибка
			if (!reader.ReadStream(read_data, read_chunk_size))
			{
				state_ = kProcessStopped;
				return;
			}
		}

		// Convert the raw block to complex float (shared with every read path).
		ConvertBlockToCplex(file_params_, read_data, casted_vec);

		// Ресемплинг блока
		resampler_.ProcessBlock(casted_vec.data(), casted_vec.size());
		const auto& processed_data = resampler_.GetProcessedData();

		// Копируем обработанные отсчёты в выходной чанк
		size_t processed_idx = 0;
		while (processed_idx < processed_data.size())
		{
			size_t remaining = send_chunk_size - chunk_pos;
			size_t to_copy = std::min(remaining, processed_data.size() - processed_idx);

			ippsCopy_32fc(processed_data.data() + processed_idx,
				chunk_to_send.data() + chunk_pos,
				to_copy);

			chunk_pos += to_copy;
			processed_idx += to_copy;
			samples_processed += to_copy;

			// Если выходной чанк заполнен — отправляем
			if (chunk_pos == send_chunk_size)
			{
				// Вычисляем временную метку для отправляемого блока
				data_info_.time_point = (samples_processed - send_chunk_size / 2) / supposed_samples;

				data_info_.data_vec.swap((std::vector<uint8_t>&)(chunk_to_send));
				SendPreparedData();

				// Подготавливаем новый чанк
				chunk_to_send.resize(send_chunk_size);
				chunk_pos = 0;
			}
		}
	}

	state_ = kNoProcess;
}

// Основной процесс чтения данных вокруг позиции
void file_source::FileDataListener::ReadAroundProcess(double pos_ratio, const int64_t chunk_size)
{

    if(!file_reader_.SetFileParams(file_params_) || (chunk_size <= 0) || pos_ratio > 1. || pos_ratio < 0.)  // Настройка файлового читателя
    {
		state_ = kProcessStopped;  // Ошибка чтения
        return;
    }
    // Чтение данных вокруг позиции
    if(!file_reader_.GetDataAround(pos_ratio, chunk_size, data_info_.data_vec) ||
		(data_info_.data_vec.size() != chunk_size * GetSampleSize(file_params_.data_type_) ))
    {
        state_ = kProcessStopped;  // Ошибка чтения
        return;
    }

	std::vector<Ipp32fc> casted_vec;
	ConvertBlockToCplex(file_params_, data_info_.data_vec, casted_vec);
    data_info_.data_vec.swap((std::vector<uint8_t>&)casted_vec);
    data_info_.time_point = pos_ratio;

    SendPreparedData();   // Успешное чтение - отправка данных
    state_ = kNoProcess;  // Сброс состояния
}

void file_source::FileDataListener::LoopReadPointsProcess()
{
	if (!file_reader_.SetFileParams(file_params_))  // Настройка файлового читателя
	{
		state_ = kProcessStopped;  // Ошибка чтения
		return;
	}
	int chunk_size = send_block_size_;
	while (state_ != kNeedStop)
	{
		chunk_size = send_block_size_;
		if (chunk_size < 0)
			break;
		double pos_ratio = 0.;
		// Чтение данных вокруг позиции
		if (!file_reader_.GetDataAround(pos_ratio, chunk_size, data_info_.data_vec) ||
			(data_info_.data_vec.size() != chunk_size * GetSampleSize(file_params_.data_type_)))
		{
			state_ = kProcessStopped;  // Ошибка чтения
			return;
		}

		std::vector<Ipp32fc> casted_vec;
		ConvertBlockToCplex(file_params_, data_info_.data_vec, casted_vec);
		data_info_.data_vec.swap((std::vector<uint8_t>&)casted_vec);
		data_info_.time_point = pos_ratio;

		SendPreparedData();   // Успешное чтение - отправка данных
	}
	
	state_ = kNoProcess;  // Сброс состояния
}

// SDR-imitation stream: the node behaves as a receiver over the file band.
//  * sweep mode (viewer): the SweepManager lays out channels across the span and
//    GetNext() hops the carrier; each hop reads one block, retunes+decimates the
//    shared resampler to the user's sdr rate, sends it, then dwells for
//    sweep_pause_msec so the display shows blocks appearing one after another.
//  * fixed mode (recording / demodulation): a single tuning (the requested
//    carrier/rate) is streamed continuously, no hopping, no pause.
// ReInit runs on every call, so changing the range at Initiate re-derives the
// pattern. This path is only reached while SDR-imitation is on.
void file_source::FileDataListener::SdrStreamProcess(InitParams setup, bool sweep)
{
	const int64_t file_sr = file_params_.samplerate_hz;
	const int64_t file_carrier = file_params_.carrier_hz;
	const int64_t total_samples = file_params_.count_of_samples;
	int chunk_size = send_block_size_;
	if (file_sr <= 0 || total_samples <= 0 || chunk_size <= 0)
	{
		state_ = kProcessStopped;
		return;
	}

	if (!file_reader_.SetFileParams(file_params_))
	{
		state_ = kProcessStopped;
		return;
	}

	// Shared resampler, re-targeted per hop (or once in fixed mode).
	resampler_.SetBaseParams(file_carrier, file_sr);

	SweepManager sweep_man;
	int64_t out_sr = 0;
	int64_t out_bw = 0;
	const int64_t requested_bw = setup.banwidth_hz; // what the consumer asked for
	if (sweep)
	{
		// `setup` here is the NEGOTIATED setup (what the receiver established), so
		// its samplerate is the actual channel rate, not necessarily the request.
		out_sr = setup.samplerate_hz;
		if (out_sr <= 0 || out_sr >= file_sr)
			out_sr = file_sr; // degenerate: sweep collapses to the full band
		const double bw_ratio = file_params_.bw_ratio_ > 0. ? file_params_.bw_ratio_ : 1.0;
		sweep_man.ReInit(file_carrier - file_sr / 2, file_carrier + file_sr / 2, out_sr, bw_ratio);
		out_bw = sweep_man.ChannelBandwidthHz();
		// Prompt 11.1: record the requested vs the actually-established band and the
		// sweep geometry, so a session can be reconstructed from the log.
		qInfo().noquote() << QStringLiteral("SDR sweep started: %1 channel(s), requested_bw=%2Hz actual_channel_bw=%3Hz, sdr_sr=%4Hz, file_sr=%5Hz, pause=%6ms")
			.arg(static_cast<int>(sweep_man.Size())).arg(requested_bw).arg(out_bw).arg(out_sr).arg(file_sr).arg(file_params_.sweep_pause_msec);
		AQUA_STATUS(FileSource, QStringLiteral("SDR sweeping %1 channels, channel BW %2 kHz")
			.arg(static_cast<int>(sweep_man.Size())).arg(out_bw / 1e3, 0, 'f', 1));
	}
	else
	{
		out_sr = setup.samplerate_hz > 0 ? setup.samplerate_hz : file_sr;
		out_bw = setup.banwidth_hz > 0 ? setup.banwidth_hz
		                               : static_cast<int64_t>(out_sr * (file_params_.bw_ratio_ > 0. ? file_params_.bw_ratio_ : 1.0));
		qInfo().noquote() << QStringLiteral("SDR stream locked: carrier=%1Hz requested_bw=%2Hz actual_bw=%3Hz sdr_sr=%4Hz file_sr=%5Hz")
			.arg(setup.carrier_hz).arg(requested_bw).arg(out_bw).arg(out_sr).arg(file_sr);
		AQUA_STATUS(FileSource, QStringLiteral("SDR locked @ %1 MHz, BW %2 kHz")
			.arg(setup.carrier_hz / 1e6, 0, 'f', 3).arg(out_bw / 1e3, 0, 'f', 1));
	}

	std::vector<uint8_t> read_buf;
	std::vector<Ipp32fc> casted;
	size_t cursor = 0;
	int64_t emitted = 0;
	const int pause_msec = sweep ? std::max(0, file_params_.sweep_pause_msec) : 0;
	// The waterfall timeline must reflect real elapsed time (including the dwell
	// pause), so a held channel occupies the right number of lines and gaps get
	// duplicated. Not the nominal block duration.
	const auto stream_start = std::chrono::steady_clock::now();
	auto last_status_tp = std::chrono::steady_clock::time_point{};

	while (state_ != kNeedStop)
	{
		chunk_size = send_block_size_;
		if (chunk_size <= 0)
			break;

		const int64_t carrier = sweep ? sweep_man.GetNext() : setup.carrier_hz;
		int64_t sr_ref = out_sr;
		resampler_.SetTargetParams(carrier, sr_ref, out_bw);
		if (sr_ref <= 0) sr_ref = out_sr;

		const size_t start = cursor % (size_t)total_samples;
		const size_t in_needed = std::min<size_t>(
			(size_t)((double)chunk_size * file_sr / sr_ref) + chunk_size + 1, (size_t)total_samples);
		const size_t cnt = std::min(in_needed, (size_t)total_samples - start);

		if (file_reader_.ReadDataFrom(start, cnt, read_buf) && !read_buf.empty())
		{
			ConvertBlockToCplex(file_params_, read_buf, casted);
			resampler_.ProcessBlock(casted.data(), casted.size());
			const auto& proc = resampler_.GetProcessedData();

			const size_t take = std::min<size_t>(chunk_size, proc.size());
			std::vector<Ipp32fc> out_chunk(proc.begin(), proc.begin() + take);
			data_info_.freq_info_.carrier_hz = carrier;
			data_info_.freq_info_.samplerate_hz = sr_ref;
			data_info_.time_point = std::chrono::duration<double>(
				std::chrono::steady_clock::now() - stream_start).count();
			data_info_.data_vec.swap(reinterpret_cast<std::vector<uint8_t>&>(out_chunk));
			SendPreparedData();

			if (++emitted <= 3 || emitted % 5000 == 0)
				qInfo().noquote() << QStringLiteral("SDR emit #%1: carrier=%2Hz sr=%3Hz")
					.arg(emitted).arg(carrier).arg(sr_ref);

			// Live status: show the carrier the receiver is currently tuned to. In
			// sweep mode the hop is ~pause-paced (>= tens of ms), so refreshing the
			// corner line each hop is cheap and reflects the scan (prompt 11.4).
			if (sweep)
			{
				const auto now = std::chrono::steady_clock::now();
				if (now - last_status_tp >= std::chrono::milliseconds(500))
				{
					last_status_tp = now;
					AQUA_STATUS(FileSource, QStringLiteral("SDR sweeping: %1 MHz")
						.arg(carrier / 1e6, 0, 'f', 3));
				}
			}
		}

		// Advance the file read cursor so successive hops walk the recording.
		cursor = (start + std::max<size_t>(cnt, 1)) % (size_t)total_samples;

		if (pause_msec > 0)
			std::this_thread::sleep_for(std::chrono::milliseconds(pause_msec));
	}
	state_ = kNoProcess;
}
