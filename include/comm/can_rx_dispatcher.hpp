#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "comm/can_frame.hpp"
#include "comm/can_rx_queue.hpp"
#include "core/task.hpp"

namespace cvc::comm {

// Takes frames out of the receive queue once per cycle and puts each one into the queue of its identifier.
// Runs on the logic thread; register it with the scheduler before every manager (SW_CANRX_014).
class CCanRxDispatcher final : public core::ITask {
public:
    static constexpr std::size_t kMaxFramesPerCycle = 256U;      // [SW_CANRX_005]
    static constexpr std::size_t kMaxIdentifiers = 32U;          // [SW_CANRX_015]
    static constexpr std::size_t kIdentifierQueueCapacity = 4U;  // [SW_CANRX_016]

    explicit CCanRxDispatcher(TCanRxQueue& rxQueue) noexcept;

    CCanRxDispatcher(const CCanRxDispatcher&) = delete;
    CCanRxDispatcher& operator=(const CCanRxDispatcher&) = delete;
    CCanRxDispatcher(CCanRxDispatcher&&) = delete;
    CCanRxDispatcher& operator=(CCanRxDispatcher&&) = delete;
    ~CCanRxDispatcher() override = default;

    // Call before the first step(); returns false without side effects on failure.
    // [SW_CANRX_015]
    [[nodiscard]]
    bool registerId(TMessageId id) noexcept;

    // Nothing to prepare; returns true (ADR 0020).
    [[nodiscard]]
    bool init() noexcept override;

    // [SW_CANRX_005] [SW_CANRX_013] [SW_CANRX_017] [SW_CANRX_018] [SW_CANRX_019]
    void step() noexcept override;

    // Takes the oldest frame of a registered identifier; returns false if there is none.
    // [SW_CANRX_013]
    [[nodiscard]]
    bool tryTake(TMessageId id, SReceivedFrame& frame) noexcept;

    // Frames discarded because the identifier queue was full; 0 for an identifier that is not registered.
    // [SW_CANRX_017]
    [[nodiscard]]
    std::uint64_t discardedFrames(TMessageId id) const noexcept;

    // [SW_CANRX_018]
    [[nodiscard]]
    std::uint64_t unregisteredFrames() const noexcept;

private:
    struct SIdentifierQueue {
        std::array<SReceivedFrame, kIdentifierQueueCapacity> frames{};
        std::size_t head = 0U;   // Index of the oldest frame.
        std::size_t count = 0U;  // Number of frames waiting.
        std::uint64_t discarded = 0U;
    };

    static constexpr std::uint8_t kNoQueue = 0xFFU;
    static_assert(kMaxIdentifiers < kNoQueue, "queue indexes must fit in std::uint8_t below kNoQueue");

    void dispatch(const SReceivedFrame& received) noexcept;

    // Index in queues_ of the identifier's queue, or kNoQueue if the identifier is not registered.
    [[nodiscard]]
    std::uint8_t queueIndexOf(std::uint32_t id) const noexcept;

    TCanRxQueue& rxQueue_;
    std::array<std::uint8_t, kMaxStandardId + 1U> queueIndex_{};  // Identifier -> index in queues_, or kNoQueue.
    std::array<SIdentifierQueue, kMaxIdentifiers> queues_{};
    std::size_t queueCount_ = 0U;
    std::uint64_t unregistered_ = 0U;
    bool started_ = false;
};

}  // namespace cvc::comm
