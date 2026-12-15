#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string_view>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "core/clock.hpp"

namespace cvc::sil {

// The central computer's bus in the software-in-the-loop test. Unlike CFakeCanBus it is used from two
// threads: the computer's receive thread calls receive(), and the logic thread (where the test runs, after
// each cycle) calls everything else.
//  - receive() waits in real time and never touches the clock, so the fake clock stays on the logic thread.
//  - deliver() timestamps a frame with the clock when it is delivered, as the socket does when it arrives.
//  - waitUntilReceived() returns once the receive thread has taken every delivered frame and has come back
//    for the next one, so the frames are in the computer's receive queue before its next cycle.
class CSilCanBus final : public comm::ICanBus {
public:
    explicit CSilCanBus(const core::IClock& clock) noexcept;

    CSilCanBus(const CSilCanBus&) = delete;
    CSilCanBus& operator=(const CSilCanBus&) = delete;
    CSilCanBus(CSilCanBus&&) = delete;
    CSilCanBus& operator=(CSilCanBus&&) = delete;
    ~CSilCanBus() override = default;

    [[nodiscard]]
    comm::EOpenResult open(std::string_view interfaceName, comm::EBusMode mode) override;
    void close() noexcept override;
    [[nodiscard]]
    comm::ESendResult send(const comm::SCanFrame& frame) override;
    [[nodiscard]]
    comm::EReceiveResult receive(comm::SReceivedFrame& received, core::TDuration timeout) override;
    [[nodiscard]]
    std::uint64_t droppedFrames() const noexcept override;
    [[nodiscard]]
    bool isBusOff() const noexcept override;
    [[nodiscard]]
    std::uint64_t busOffCount() const noexcept override;

    // Puts a frame on the bus for the computer, timestamped now. Call from the thread that owns the clock.
    // While the computer's controller is bus-off it hears nothing, so the frame is lost.
    void deliver(const comm::SCanFrame& frame);

    // The computer's CAN controller goes bus-off, then is restarted (SW_CAN_019, SW_CAN_021).
    void enterBusOff();
    void restartAfterBusOff();

    // Takes the oldest frame the computer sent; returns false if there is none.
    [[nodiscard]]
    bool takeTransmitted(comm::SCanFrame& frame);

    // Waits until the receive thread has taken every delivered frame and has come back for the next one.
    // Returns false if that has not happened within five seconds (real time).
    [[nodiscard]]
    bool waitUntilReceived();

private:
    const core::IClock& clock_;
    std::mutex mutex_;
    std::condition_variable changed_;
    bool open_ = false;
    std::deque<comm::SReceivedFrame> received_;
    std::deque<comm::SCanFrame> transmitted_;
    std::uint64_t receiveCalls_ = 0U;          // Calls of receive() so far.
    std::uint64_t callOfLastTakenFrame_ = 0U;  // The receive() call that took the last frame.
    std::atomic<bool> busOff_{false};
    std::atomic<std::uint64_t> busOffs_{0U};
};

}  // namespace cvc::sil
