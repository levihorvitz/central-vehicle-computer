#pragma once

#include <atomic>
#include <cstdint>
#include <string_view>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "core/clock.hpp"

struct can_frame;

namespace cvc::comm {

class CSocketCanBus final : public ICanBus {
public:
    explicit CSocketCanBus(core::IClock& clock);

    CSocketCanBus(const CSocketCanBus&) = delete;
    CSocketCanBus& operator=(const CSocketCanBus&) = delete;
    CSocketCanBus(CSocketCanBus&&) = delete;
    CSocketCanBus& operator=(CSocketCanBus&&) = delete;
    ~CSocketCanBus() override;

    [[nodiscard]]
    EOpenResult open(std::string_view interfaceName, EBusMode mode) override;
    void close() noexcept override;
    [[nodiscard]]
    ESendResult send(const SCanFrame& frame) override;
    [[nodiscard]]
    EReceiveResult receive(SReceivedFrame& received, core::TDuration timeout) override;
    [[nodiscard]]
    std::uint64_t droppedFrames() const noexcept override;
    [[nodiscard]]
    bool isBusOff() const noexcept override;
    [[nodiscard]]
    std::uint64_t busOffCount() const noexcept override;

private:
    // Follows the controller's state with a frame read from the socket, and returns whether the frame is one
    // to deliver (SW_CAN_002, SW_CAN_011, SW_CAN_019, SW_CAN_021).
    [[nodiscard]]
    bool handleReadFrame(const can_frame& kernelFrame) noexcept;

    // Follows the controller's state from an error frame of the kernel (SW_CAN_019, SW_CAN_021).
    void handleErrorFrame(std::uint32_t canId, std::uint8_t controllerStatus) noexcept;

    void leaveBusOff() noexcept { busOff_.store(false, std::memory_order_relaxed); }

    template <typename TResult>
    [[nodiscard]]
    TResult latchInterfaceLost() noexcept {
        interfaceLost_.store(true, std::memory_order_relaxed);
        return TResult::kInterfaceLost;
    }

    core::IClock& clock_;
    int fd_ = -1;
    EBusMode mode_ = EBusMode::kSimulation;
    std::atomic<std::uint64_t> dropped_{0U};
    std::atomic<bool> interfaceLost_{false};
    std::atomic<bool> busOff_{false};
    std::atomic<std::uint64_t> busOffs_{0U};
};

}  // namespace cvc::comm
