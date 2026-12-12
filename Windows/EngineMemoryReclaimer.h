#pragma once
#include <array>
#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>

namespace harukoto::engine {
// PERF-04d: a mirror can defer dropping at most two references, including
// the one being destroyed. Never wait for capacity or run a deleter under
// the queue lock. Other readers may independently keep the same views alive.
class MemoryReclaimer {
public:
    static constexpr std::size_t Capacity = 2;
    MemoryReclaimer() = default;
    MemoryReclaimer(const MemoryReclaimer &) = delete;
    MemoryReclaimer &operator=(const MemoryReclaimer &) = delete;
    ~MemoryReclaimer() {
        if (!worker_.joinable()) return;
        {
            std::lock_guard<std::mutex> lock(mutex_);
            stopping_ = true;
        }
        ready_->notify_one();
        worker_.join();
    }

    // False leaves ownership with the caller for synchronous release.
    bool tryRetire(std::shared_ptr<const void> &value) noexcept {
        if (!value) return false;
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopping_ || count_ == Capacity) return false;
        if (!worker_.joinable()) {
            try {
                ready_.emplace();
                worker_ = std::thread([this] { run(); });
            } catch (...) {
                stopping_ = true; // No repeated startup attempts under resource pressure.
                return false;
            }
        }
        slots_[(head_ + count_) % Capacity] = std::move(value);
        ++count_;
        ready_->notify_one();
        return true;
    }
private:
    std::mutex mutex_;
    std::optional<std::condition_variable> ready_;
    std::thread worker_;
    std::array<std::shared_ptr<const void>, Capacity> slots_;
    std::size_t head_ = 0, count_ = 0;
    bool stopping_ = false;

    void run() {
        std::unique_lock<std::mutex> lock(mutex_);
        for (;;) {
            ready_->wait(lock, [this] { return stopping_ || count_; });
            if (!count_) return; // Shutdown drains all accepted references first.
            auto view = std::move(slots_[head_]);
            lock.unlock();
            view.reset();
            lock.lock();
            head_ = (head_ + 1) % Capacity;
            --count_;
        }
    }
};
} // namespace harukoto::engine
