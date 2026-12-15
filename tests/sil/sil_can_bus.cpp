#include "sil/sil_can_bus.hpp"

#include <chrono>

namespace cvc::sil {

using comm::EOpenResult;
using comm::EReceiveResult;
using comm::ESendResult;

CSilCanBus::CSilCanBus(const core::IClock& clock) noexcept : clock_(clock) {}

EOpenResult CSilCanBus::open(std::string_view /*interfaceName*/, comm::EBusMode /*mode*/) {
    const std::lock_guard<std::mutex> lock(mutex_);
    open_ = true;
    return EOpenResult::kOpened;
}

void CSilCanBus::close() noexcept {
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        open_ = false;
    }
    changed_.notify_all();
}

ESendResult CSilCanBus::send(const comm::SCanFrame& frame) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (!open_) {
        return ESendResult::kNotOpen;
    }
    if (busOff_.load()) {
        return ESendResult::kBusOff;
    }
    transmitted_.push_back(frame);
    return ESendResult::kAccepted;
}

EReceiveResult CSilCanBus::receive(comm::SReceivedFrame& received, core::TDuration timeout) {
    std::unique_lock<std::mutex> lock(mutex_);
    // The receive thread calls again only after it has pushed the previous frame into the receive queue.
    ++receiveCalls_;
    changed_.notify_all();
    changed_.wait_for(lock, timeout, [this] {
        return !open_ || !received_.empty();
    });
    if (!open_) {
        return EReceiveResult::kNotOpen;
    }
    if (received_.empty()) {
        return EReceiveResult::kTimeout;
    }
    received = received_.front();
    received_.pop_front();
    callOfLastTakenFrame_ = receiveCalls_;
    return EReceiveResult::kReceived;
}

std::uint64_t CSilCanBus::droppedFrames() const noexcept {
    return 0U;
}

bool CSilCanBus::isBusOff() const noexcept {
    return busOff_.load();
}

std::uint64_t CSilCanBus::busOffCount() const noexcept {
    return busOffs_.load();
}

void CSilCanBus::enterBusOff() {
    if (!busOff_.exchange(true)) {
        busOffs_.fetch_add(1U);
    }
}

void CSilCanBus::restartAfterBusOff() {
    busOff_.store(false);
}

void CSilCanBus::deliver(const comm::SCanFrame& frame) {
    if (busOff_.load()) {
        return;
    }
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        received_.push_back(comm::SReceivedFrame{frame, clock_.now()});
    }
    changed_.notify_all();
}

bool CSilCanBus::takeTransmitted(comm::SCanFrame& frame) {
    const std::lock_guard<std::mutex> lock(mutex_);
    if (transmitted_.empty()) {
        return false;
    }
    frame = transmitted_.front();
    transmitted_.pop_front();
    return true;
}

bool CSilCanBus::waitUntilReceived() {
    std::unique_lock<std::mutex> lock(mutex_);
    return changed_.wait_for(lock, std::chrono::seconds(5), [this] {
        return received_.empty() && receiveCalls_ > callOfLastTakenFrame_;
    });
}

}  // namespace cvc::sil
