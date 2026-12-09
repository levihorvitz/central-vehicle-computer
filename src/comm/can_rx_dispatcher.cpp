#include <cstddef>
#include <cstdint>

#include "comm/can_rx_dispatcher.hpp"

namespace cvc::comm {

CCanRxDispatcher::CCanRxDispatcher(TCanRxQueue& rxQueue) noexcept : rxQueue_(rxQueue) {
    queueIndex_.fill(kNoQueue);
}

bool CCanRxDispatcher::registerId(TMessageId id) noexcept {
    if (started_ || queueCount_ == kMaxIdentifiers || id > kMaxStandardId || queueIndex_[id] != kNoQueue) {
        return false;
    }
    queueIndex_[id] = static_cast<std::uint8_t>(queueCount_);
    ++queueCount_;
    return true;
}

bool CCanRxDispatcher::init() noexcept {
    return true;
}

void CCanRxDispatcher::step() noexcept {
    started_ = true;

    SReceivedFrame received{};
    for (std::size_t taken = 0U; taken < kMaxFramesPerCycle && rxQueue_.tryPop(received); ++taken) {
        dispatch(received);
    }
}

bool CCanRxDispatcher::tryTake(TMessageId id, SReceivedFrame& frame) noexcept {
    const std::uint8_t index = queueIndexOf(id);
    if (index == kNoQueue) {
        return false;
    }
    SIdentifierQueue& queue = queues_[index];
    if (queue.count == 0U) {
        return false;
    }
    frame = queue.frames[queue.head];
    queue.head = (queue.head + 1U) % kIdentifierQueueCapacity;
    --queue.count;
    return true;
}

std::uint64_t CCanRxDispatcher::discardedFrames(TMessageId id) const noexcept {
    const std::uint8_t index = queueIndexOf(id);
    return index == kNoQueue ? 0U : queues_[index].discarded;
}

std::uint64_t CCanRxDispatcher::unregisteredFrames() const noexcept {
    return unregistered_;
}

void CCanRxDispatcher::dispatch(const SReceivedFrame& received) noexcept {
    const std::uint8_t index = queueIndexOf(received.frame.id);
    if (index == kNoQueue) {
        ++unregistered_;
        return;
    }
    SIdentifierQueue& queue = queues_[index];
    if (queue.count == kIdentifierQueueCapacity) {
        ++queue.discarded;
        return;
    }
    queue.frames[(queue.head + queue.count) % kIdentifierQueueCapacity] = received;
    ++queue.count;
}

std::uint8_t CCanRxDispatcher::queueIndexOf(std::uint32_t id) const noexcept {
    return id > kMaxStandardId ? kNoQueue : queueIndex_[id];
}

}  // namespace cvc::comm
