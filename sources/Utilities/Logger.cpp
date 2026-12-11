#include "Logger.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>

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
    // Meyers singleton: constructed on first use, destroyed at exit.
    static Logger instance;
    return instance;
}

void Logger::EnsureOpen()
{
    if (opened_)
        return;
    stream_.open(file_path_.toLocal8Bit().constData(), std::ios::app);
    opened_ = stream_.is_open();
}

void Logger::Write(const QString& level, const QString& subsystem, const QString& text)
{
    const QMutexLocker locker(&mutex_);
    EnsureOpen();
    if (!opened_)
        return; // Never let a logging failure disturb the application.
    const QString line = QDateTime::currentDateTime().toString("yyyy-MM-dd hh:mm:ss.zzz");
    stream_ << "[" << line.toUtf8().constData() << "] ["
            << level.toUtf8().constData() << "] ["
            << subsystem.toUtf8().constData() << "] "
            << text.toUtf8().constData() << "\n";
    stream_.flush();
}
