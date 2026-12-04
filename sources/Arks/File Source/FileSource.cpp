#include "FileSource.h"

#include <qdebug.h>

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
	connect(dialog_, &FileSourceDialog::UpdateSourceNeed, this, &FileSourceArk::UpdateSource);
	UpdateSource();
}

file_source::FileSourceArk::~FileSourceArk()
{
	listener_man_.StopAllReaders();
    qDebug() << "File source destroyed! \n";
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
    
	if (parrent_type & FileSrcDove::kGetDescription)
	{
		if (descr_.file_name_.isEmpty() || descr_.count_of_samples == 0) return false;
		sent_dove->description = this->descr_;
		//Do smth
	}
    // Обработка специализированных команд для файлового источника
    if (parrent_type & aqua::DoveParrent::kSpecialThought)
    {
        auto file_src_dove = std::dynamic_pointer_cast<FileSrcDove>(sent_dove);
        if (!file_src_dove)
            throw std::invalid_argument("wrong thought type!");
            
        const auto file_src_thought = file_src_dove->special_thought;
        
        // Инициализация читателя
		if (file_src_thought & FileSrcDove::SpecThought::kInitiate)
		{
			listener_man_.InitReader(target_ark, *file_src_dove->setup);
		}
        if (file_src_thought & FileSrcDove::SpecThought::kSetChunkSize)
        {
            listener_man_.UpdateChunkSize(target_ark, file_src_dove->setup->chunk_size);
        }
        
        // 
		for (auto read_type : { FileSrcDove::kAskChunkAround, FileSrcDove::kAskChunksInRange, FileSrcDove::kAskLoopInRange }) {
			if (file_src_thought & read_type){
				listener_man_.StartReading(target_ark, file_src_dove->time_bounds, read_type);
			}
		}

        if (file_src_thought & FileSrcDove::SpecThought::kSetFileName)
        {
            const QString file_name = file_src_dove->description->file_name_;
            if (!dialog_->InitFromFileName(file_name)) {
                dialog_->exec();
            }
            else {
                dialog_->StartProcessingParams();
            }
        }//kSetFile
    }
    return ArkBase::PostDove(sent_dove);
}

aqua::ArkType file_source::FileSourceArk::GetArkType() const
{
    return aqua::ArkType::kFileSource;
}

QJsonObject file_source::FileSourceArk::GetSettings() const
{
    QJsonObject settings;
    if (!descr_.file_name_.isEmpty())
        settings.insert(QStringLiteral("file_name"), descr_.file_name_);
    return settings;
}

void file_source::FileSourceArk::SetSettings(const QJsonObject& settings)
{
    const QString file_name = settings.value(QStringLiteral("file_name")).toString();
    if (file_name.isEmpty())
        return;

    dialog_->InitFromFileName(file_name);
    UpdateSource();
}

void file_source::FileSourceArk::UpdateSource()
{
	listener_man_.StopAllReaders();
    this->descr_ = dialog_->GetFileInfo(); //Update descr, according ui
	descr_.bw_ratio_ = bw_filter_koeff_c_expr;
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
