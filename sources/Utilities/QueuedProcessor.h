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

#include <atomic>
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
        // safe to call repeatedly. No-op if already running.
        void Start(std::function<void(const DataInfo&)> handler, size_t capacity = 16);
        // Stop the worker and drain. Safe to call multiple times.
        void Stop();

        // Enqueue a block for processing. Returns false if dropped (full).
        bool Submit(const DataInfo& info);

        bool IsRunning() const { return running_.load(std::memory_order_relaxed); }

    private:
        void WorkerLoop();

        aqua_queue::ObjQue<DataInfo> queue_;
        std::function<void(const DataInfo&)> handler_;
        std::thread worker_;
        std::atomic_bool running_{ false };
    };
}
