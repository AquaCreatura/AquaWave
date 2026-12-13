#include "QueuedProcessor.h"

#include "Utilities/Logger.h"

#include <chrono>

using namespace aqua;

QueuedProcessor::~QueuedProcessor()
{
    Stop();
}

void QueuedProcessor::Start(std::function<void(const DataInfo&)> handler, size_t capacity, QString name, bool keep_latest)
{
    if (running_.load(std::memory_order_relaxed))
        return;
    handler_ = std::move(handler);
    name_ = name.isEmpty() ? QStringLiteral("queue") : name;
    keep_latest_ = keep_latest;
    dropped_.store(0, std::memory_order_relaxed);
    last_drop_log_ = {};
    queue_.Resize(capacity);
    running_.store(true, std::memory_order_release);
    worker_ = std::thread(&QueuedProcessor::WorkerLoop, this);
}

void QueuedProcessor::Stop()
{
    if (!running_.load(std::memory_order_relaxed))
    {
        if (worker_.joinable())
            worker_.join();
        return;
    }
    running_.store(false, std::memory_order_release);
    if (worker_.joinable())
        worker_.join();
}

void QueuedProcessor::NoteDrop(uint64_t add)
{
    const uint64_t total = dropped_.fetch_add(add, std::memory_order_relaxed) + add;
    const auto now = std::chrono::steady_clock::now();
    if (total <= add || now - last_drop_log_ >= std::chrono::seconds(1))
    {
        last_drop_log_ = now;
        Logger::Instance().Write("WARN", name_,
            QStringLiteral("queue overload: %1 block(s) discarded, capacity reached").arg(total));
    }
}

bool QueuedProcessor::Submit(const DataInfo& info)
{
    if (!running_.load(std::memory_order_relaxed))
        return false;
    DataInfo copy = info;           // one copy; the ring owns it from here
    if (queue_.push_swap(copy))     // false => full
        return true;

    // Full. In keep-latest mode the worker will drain to the newest anyway, so a
    // rejected push is rare; in ordered mode the newest is dropped to bound memory
    // while the kept blocks stay in sequence. Either way, record it (prompt 9).
    NoteDrop(1);
    return false;
}

void QueuedProcessor::WorkerLoop()
{
    while (running_.load(std::memory_order_acquire))
    {
        if (!queue_.IsReadAvailable())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }

        // Drain the backlog. A visualizer only cares about the freshest block, so it
        // keeps popping and discards the stale ones; an ordered consumer processes
        // each block one at a time.
        if (keep_latest_)
        {
            DataInfo newest = queue_.pop();
            uint64_t stale = 0;
            while (queue_.IsReadAvailable())
            {
                newest = queue_.pop();
                ++stale;
            }
            if (stale > 0)
                NoteDrop(stale);
            if (handler_)
                handler_(newest);
        }
        else
        {
            DataInfo item = queue_.pop();
            if (handler_)
                handler_(item);
        }
    }
}
