#pragma once
// Logger.h - a tiny, thread-safe file logger.
//
// Every user-facing status (see StatusCenter) is mirrored here so a session can
// be reconstructed after the fact. Header declares the class; the single
// translation unit Logger.cpp owns the file handle. Deliberately not a QObject:
// it is called from worker threads (readers, demodulators) as well as the GUI.

#include <QString>
#include <QMutex>

#include <fstream>

namespace aqua
{
    class Logger
    {
    public:
        // Process-wide instance. The log lives next to the executable.
        static Logger& Instance();

        // Append one timestamped line. Safe to call from any thread.
        void Write(const QString& level, const QString& subsystem, const QString& text);

        // Full path of the active log file (resolved on first use).
        const QString& FilePath() const { return file_path_; }

    private:
        Logger();
        ~Logger();
        Logger(const Logger&) = delete;
        Logger& operator=(const Logger&) = delete;

        void EnsureOpen();

        QMutex       mutex_;
        std::ofstream stream_;
        QString      file_path_;
        bool         opened_{ false };
    };
}

// Convenience macros mirroring the existing aqua_log severities, but to file.
#define AQUA_LOGF_INFO(sub, text)  ::aqua::Logger::Instance().Write("INFO",  #sub, text)
#define AQUA_LOGF_WARN(sub, text)  ::aqua::Logger::Instance().Write("WARN",  #sub, text)
#define AQUA_LOGF_ERROR(sub, text) ::aqua::Logger::Instance().Write("ERROR", #sub, text)
