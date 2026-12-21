#include "StatusCenter.h"

#include "Logger.h"

using namespace aqua;

StatusCenter::StatusCenter()
{
    // Queued cross-thread delivery needs the type registered.
    qRegisterMetaType<aqua::StatusEntry>("aqua::StatusEntry");
}

StatusCenter::~StatusCenter() = default;

StatusCenter& StatusCenter::Instance()
{
    // Как и Logger, живёт до конца процесса: сигналы статуса приходят от
    // рабочих потоков и статических деструкторов уже после выхода из main.
    // Разрушенный QObject с подписками на выходе - источник порчи памяти.
    static StatusCenter* instance = new StatusCenter();
    return *instance;
}

void StatusCenter::Status(const QString& subsystem, const QString& text)
{
    StatusEntry entry;
    entry.time      = QDateTime::currentDateTime();
    entry.subsystem = subsystem;
    entry.text      = text;

    QString summary;
    {
        const QMutexLocker locker(&mutex_);
        history_.append(entry);
        while (history_.size() > kMaxHistory)
            history_.removeFirst();
        summary_ = subsystem + ": " + text;
        summary = summary_;
    }

    // Mirror to the log file (Logger is itself thread-safe).
    Logger::Instance().Write("STATUS", subsystem, text);

    // Auto-connection queues these onto the GUI thread when called from a worker.
    // Emit the locally captured summary (not the member) to avoid a data race if
    // another thread updates it between the unlock and the emit.
    emit StatusAppended(entry);
    emit SummaryChanged(summary);
}

QString StatusCenter::Summary() const
{
    const QMutexLocker locker(&mutex_);
    return summary_;
}

QList<StatusEntry> StatusCenter::History() const
{
    const QMutexLocker locker(&mutex_);
    return history_;
}
