#include "QueuedProcessor.h"

#include <chrono>

using namespace aqua;

QueuedProcessor::~QueuedProcessor()
{
    Stop();
}

void QueuedProcessor::Start(std::function<void(const DataInfo&)> handler, size_t capacity)
{
    if (running_.load(std::memory_order_relaxed))
        return;
    handler_ = std::move(handler);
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

bool QueuedProcessor::Submit(const DataInfo& info)
{
    if (!running_.load(std::memory_order_relaxed))
        return false;
    DataInfo copy = info;           // one copy; the ring owns it from here
    return queue_.push_swap(copy);   // false => full, block dropped
}

void QueuedProcessor::WorkerLoop()
{
    while (running_.load(std::memory_order_acquire))
    {
        if (queue_.IsReadAvailable())
        {
            DataInfo item = queue_.pop();
            if (handler_)
                handler_(item);
            continue;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
}
