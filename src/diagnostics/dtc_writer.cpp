#include "diagnostics/dtc_writer.hpp"

#include <exception>

namespace cvc::diagnostics {

CDtcWriter::CDtcWriter(const CDtcFile& file) noexcept : file_(file) {}

CDtcWriter::~CDtcWriter() {
    stop();
}

bool CDtcWriter::start() {
    if (thread_.joinable()) {
        return false;
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        stopRequested_ = false;
    }
    try {
        thread_ = std::thread(&CDtcWriter::run, this);
    } catch (const std::exception&) {
        return false;
    }
    return true;
}

void CDtcWriter::stop() noexcept {
    if (!thread_.joinable()) {
        return;
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        stopRequested_ = true;
    }
    wakeUp_.notify_one();
    thread_.join();
}

bool CDtcWriter::offer(const SDtcSnapshot& snapshot) noexcept {
    std::unique_lock<std::mutex> lock(mutex_, std::try_to_lock);
    if (!lock.owns_lock()) {
        return false;
    }
    pending_ = snapshot;
    hasPending_ = true;
    lock.unlock();
    wakeUp_.notify_one();
    return true;
}

std::uint64_t CDtcWriter::writes() const noexcept {
    return writes_.load(std::memory_order_relaxed);
}

std::uint64_t CDtcWriter::failedWrites() const noexcept {
    return failedWrites_.load(std::memory_order_relaxed);
}

void CDtcWriter::run() noexcept {
    SDtcSnapshot toWrite;
    while (true) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wakeUp_.wait(lock, [this] {
                return hasPending_ || stopRequested_;
            });
            if (!hasPending_) {
                return;  // Stop requested and nothing left to write.
            }
            toWrite = pending_;  // Copied under the lock, written without it.
            hasPending_ = false;
        }
        if (file_.save(toWrite)) {
            writes_.fetch_add(1U, std::memory_order_relaxed);
        } else {
            failedWrites_.fetch_add(1U, std::memory_order_relaxed);
        }
    }
}

}  // namespace cvc::diagnostics
