#pragma once
// StatusCenter.h - the real-time status bus.
//
// Any node (running on its worker thread or the GUI thread) calls Status() to
// announce something. The center:
//   * keeps a capped history of entries,
//   * mirrors every entry to the log file (Logger),
//   * tracks a one-line "summary" of the current process state,
//   * broadcasts Qt signals so the bottom-right status line and the status
//     window update live, even across threads (queued connections).

#include <QDateTime>
#include <QList>
#include <QMetaType>
#include <QMutex>
#include <QObject>
#include <QString>

namespace aqua
{
    struct StatusEntry
    {
        QDateTime time;
        QString   subsystem;
        QString   text;

        QString ToString() const
        {
            return time.toString("hh:mm:ss") + "  [" + subsystem + "]  " + text;
        }
    };

    class StatusCenter : public QObject
    {
        Q_OBJECT
    public:
        static StatusCenter& Instance();

        // Announce a status. Thread-safe; emits signals for live UI updates and
        // writes the entry to the log file.
        void Status(const QString& subsystem, const QString& text);

        // Latest one-line summary (shown in the bottom-right corner).
        QString Summary() const;

        // Full history, oldest first, for the status window.
        QList<StatusEntry> History() const;

    signals:
        void StatusAppended(const aqua::StatusEntry& entry);
        void SummaryChanged(const QString& summary);

    private:
        StatusCenter();
        ~StatusCenter() override;
        StatusCenter(const StatusCenter&) = delete;
        StatusCenter& operator=(const StatusCenter&) = delete;

        mutable QMutex mutex_;
        QList<StatusEntry> history_;
        QString summary_;
        static constexpr int kMaxHistory = 500;
    };
}

Q_DECLARE_METATYPE(aqua::StatusEntry)

// One-liner for nodes: report a live status to the corner line + log + window.
#define AQUA_STATUS(sub, text) ::aqua::StatusCenter::Instance().Status(#sub, (text))
