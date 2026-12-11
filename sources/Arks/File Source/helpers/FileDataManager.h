#include "DSP Tools/Resampler/ResamplerMan.h"
#include "FileReadCore.h"

#ifdef emit
#undef emit
#endif
#include <tbb/spin_mutex.h>
#define emit

#include <future>
#include <unordered_map>

using namespace aqua;

namespace file_source
{
    // Internal read mode for the file reader (not part of the request API).
    enum class ReadKind
    {
        kAround,        // one chunk around a point
        kSingleInRange, // one pass over a range
        kLoopInRange,   // cyclic streaming over a range
        kSdr,           // SDR-imitation: sweep the span or stream one tuning
    };

    // Convert a raw file block into complex float samples (shared by every
    // reading path so the data-type handling lives in exactly one place).
    void ConvertBlockToCplex(const FileSourceDescription& params,
                             std::vector<uint8_t>& read_data,
                             std::vector<Ipp32fc>& out_cplex);

    class FileDataListener
    {
    public:
        // Состояния слушателя (битовая маска)
        enum ListenerState
        {
            kNoProcess      = 0,          // Без обработки
            kProcessStopped = 1 << 0,     // Процесс остановлен
            kReadAround     = 1 << 1,     // Режим чтения вокруг позиции 
            kReadCyclic     = 1 << 2,     // Циклическое чтение 
			kSingleReadInRange = 1 << 3,  // Чтение блоков в указанном диапазоне
			kLoopReadInRange   = 1 << 4,  // Циклическое чтение блоков в указанном диапазоне
			kNeedStop		   = 1 << 20,  //Запрос на остановку чтения
        };

    public:
        // Конструктор: принимает weak_ptr на ARK и параметры файла
        FileDataListener(const aqua::ArkWptr& weak_ptr, const FileSourceDescription& params);
        
        // Установка базовых параметров (частота, размер блока и т. д.)
        void SetBaseParams(InitParams &setup);
		void SetChunkSize(const int chunk_size);
        // Остановка процесса чтения
        void WaitProcess();
		void WaitProcessLocked();
        
        // Асинхронный запуск чтения вокруг позиции (pos_ratio — относительная позиция в файле)
        bool StartSingleAround(double pos_ratio);
		// Асинхронный запуск чтения чанками в указанных пределах (start_pos, end_pos - относительная позиция в файле)
		bool StartSingleInRange(const Limits<double>& time_bounds);

		// Асинхронный запуск циклического чтения чанками в указанных пределах (start_pos, end_pos - относительная позиция в файле)
		bool StartLoopInRange(const Limits<double>& time_bounds);

		// SDR-imitation streaming. In sweep mode the reader hops the carrier across
		// the span (SweepManager) with a dwell pause; in fixed mode it streams one
		// tuning (setup.carrier_hz) continuously. Config comes from the bound
		// FileSourceDescription (sdr_* fields).
		bool StartSdrStream(const InitParams& setup, bool sweep);

        // Получение текущего состояния слушателя
        const ListenerState GetState() const;

    private:
		/*
		* Чтение данных в 
		* - pos_ratio — относительная позиция (0.0–1.0)
		* - out_data_size — требуемый размер данных после ресемплера
		*/
		void ReadChunksInRangeProcess(const Limits<double>& time_bounds);

		/*
		* Чтение данных в
		* - pos_ratio — относительная позиция (0.0–1.0)
		* - out_data_size — требуемый размер данных после ресемплера
		*/
		void LoopReadInRangeProcess(const Limits<double>& time_bounds);
		
		// Body of the SDR-imitation stream (sweep or fixed).
		void SdrStreamProcess(InitParams setup, bool sweep);

        /*
         * Чтение данных вокруг указанной позиции:
         * - pos_ratio — относительная позиция (0.0–1.0)
         * - out_data_size — требуемый размер данных после ресемплера
         */
        void ReadAroundProcess(double pos_ratio, int64_t out_data_size);
		void LoopReadPointsProcess();
        // Отправка подготовленных данных (вероятно, в ARK)
        void SendPreparedData();

    private:
        std::future<void> process_anchor_;   // "Якорь" — управляет асинхронной задачей
        aqua::DataInfo data_info_;        // Информация о данных (переиспользуется для оптимизации)
        ListenerState state_{kNoProcess};    // Текущее состояние слушателя
        aqua_resampler::ResamplerManager resampler_; // Ресемплер
        const aqua::ArkWptr target_ark_;       // Ссылка на weak_ptr целевого ARK
        int64_t send_block_size_;                 // Размер блока данных
		int64_t read_block_size_;					// Размер блока данных при чтении
		double resample_ratio_;
        const FileSourceDescription& file_params_;          // Параметры файла (константная ссылка)
		tbb::spin_mutex init_mutex_;
		FileReader		file_reader_;
    };

    // Менеджер слушателей файловых данных
    class FileDataManager
    {
    public:
        // Конструктор: принимает параметры файла
        FileDataManager(const FileSourceDescription& params);
        
        // Инициализация слушателя для ARK (если его ещё нет)
        void InitReader(const aqua::ArkWptr& reader, InitParams &setup);
		void UpdateChunkSize(const aqua::ArkWptr& reader, const int chunk_size);
        
        // Запуск чтения вокруг позиции для указанного ARK
        void StartReading(const aqua::ArkWptr& reader, Limits<double> time_bounds, const ReadKind read_kind);

        // SDR-imitation streaming for the given reader.
        void StartSdrStream(const aqua::ArkWptr& reader, const InitParams& setup, bool sweep);

        // Удаление слушателя для указанного ARK
        void DeleteReader(const aqua::ArkWptr& reader);
		void StopAllReaders();
    private:
        std::unordered_map<std::weak_ptr<aqua::ArkInterface>, FileDataListener, 
            aqua::WeakPtrHash<aqua::ArkInterface>, aqua::WeakPtrEqual<aqua::ArkInterface>> listeners_; //Это инструкция для обращения с хэшом weak pointer
        const FileSourceDescription& params_; // Параметры файла
    };
};
