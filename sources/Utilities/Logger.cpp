#include "Logger.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>

using namespace aqua;

Logger::Logger()
{
    const QString dir = QCoreApplication::applicationDirPath() + "/logs";
    QDir().mkpath(dir);
    const QString stamp = QDateTime::currentDateTime().toString("yyyyMMdd");
    file_path_ = dir + "/aquawave_" + stamp + ".log";
}

Logger::~Logger()
{
    if (stream_.is_open())
        stream_.close();
}

Logger& Logger::Instance()
{
    // Живёт до конца процесса: Qt пишет предупреждения и во время разрушения
    // QApplication, а статические деструкторы - уже после выхода из main.
    // Разрушенный логгер превратился бы в висячий объект (порча кучи на выходе),
    // поэтому намеренно не уничтожаем его.
    static Logger* instance = new Logger();
    return *instance;
}

void Logger::EnsureOpen()
{
    if (opened_)
        return;
    stream_.open(file_path_.toLocal8Bit().constData(), std::ios::app);
    opened_ = stream_.is_open();
    if (opened_)
    {
        // Continue counting from the existing file size (append mode).
        written_bytes_ = QFileInfo(file_path_).size();
    }
}

// Close the current file, shift the numbered backups (.1 -> .2 ...) and reopen a
// fresh active file. Caller holds the mutex.
void Logger::RotateIfNeeded()
{
    if (!opened_ || written_bytes_ < kMaxBytes)
        return;

    stream_.close();
    opened_ = false;

    // Drop the oldest backup, shift the rest: aquawave.log.4 -> .5, .3 -> .4, ...
    QFile::remove(file_path_ + "." + QString::number(kKeepBackups));
    for (int i = kKeepBackups - 1; i >= 1; --i)
    {
        const QString from = file_path_ + "." + QString::number(i);
        const QString to   = file_path_ + "." + QString::number(i + 1);
        if (QFile::exists(from))
            QFile::rename(from, to);
    }
    QFile::rename(file_path_, file_path_ + ".1");

    stream_.open(file_path_.toLocal8Bit().constData(), std::ios::app);
    opened_ = stream_.is_open();
    written_bytes_ = 0;
}

void Logger::Write(const QString& level, const QString& subsystem, const QString& text)
{
    const QMutexLocker locker(&mutex_);
    EnsureOpen();
    RotateIfNeeded();
    if (!opened_)
        return; // Never let a logging failure disturb the application.
    const QString line = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
    const QByteArray utf8 = "[" + line.toUtf8() + "] ["
            + level.toUtf8() + "] ["
            + subsystem.toUtf8() + "] "
            + text.toUtf8() + "\n";
    stream_.write(utf8.constData(), utf8.size());
    stream_.flush();
    written_bytes_ += utf8.size();
}
