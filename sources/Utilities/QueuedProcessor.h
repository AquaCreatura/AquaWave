#pragma once
// QueuedProcessor.h - decouples a consumer from its producer thread.
//
// A signal source streams blocks by calling SendData() on every sink from its
// own reader thread. If a sink does heavy work inline it throttles the source
// and every other sink. A QueuedProcessor gives a sink a single-producer /
// single-consumer ring: SendData() only enqueues and returns immediately, while
// a dedicated worker thread dequeues and runs the real handler. When the queue
// is full the newest block is dropped, so the source is never blocked and the
// sink always renders roughly the latest data.

#include "Arks/Interfaces/ark_defs.h"
#include "Utilities/aqua_obj_queue.h"

#include <QString>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <thread>

namespace aqua
{
    class QueuedProcessor
    {
    public:
        QueuedProcessor() = default;
        ~QueuedProcessor();

        QueuedProcessor(const QueuedProcessor&) = delete;
        QueuedProcessor& operator=(const QueuedProcessor&) = delete;

        // Start the worker. `handler` runs on the worker thread and must be
        // safe to call repeatedly. No-op if already running. `name` labels the
        // queue in overflow logs (prompt 9: dropped blocks must be recorded).
        //
        // `keep_latest` selects the overflow policy (prompt 9):
        //   * true  - visualizers: on backlog the worker skips straight to the
        //             newest block and discards the stale ones, so the picture is
        //             always current.
        //   * false - demodulator-like: every block is processed in submission
        //             order; when the queue is full the incoming block is dropped,
        //             preserving the sequence of what is kept.
        void Start(std::function<void(const DataInfo&)> handler, size_t capacity = 16,
                   QString name = QString(), bool keep_latest = false);
        // Stop the worker and drain. Safe to call multiple times.
        void Stop();

        // Enqueue a block for processing. Returns false if dropped (full).
        bool Submit(const DataInfo& info);

        bool IsRunning() const { return running_.load(std::memory_order_relaxed); }

        // Number of blocks dropped so far because the queue was full.
        uint64_t Dropped() const { return dropped_.load(std::memory_order_relaxed); }

    private:
        void WorkerLoop();
        // Record `add` discarded blocks and emit a time-throttled warning log.
        void NoteDrop(uint64_t add);

        aqua_queue::ObjQue<DataInfo> queue_;
        std::function<void(const DataInfo&)> handler_;
        std::thread worker_;
        std::atomic_bool running_{ false };
        bool         keep_latest_{ false };
        QString      name_;
        std::atomic<uint64_t> dropped_{ 0 };
        // Time-based throttle for the overflow log (only touched from the producer).
        std::chrono::steady_clock::time_point last_drop_log_{};
    };
}
