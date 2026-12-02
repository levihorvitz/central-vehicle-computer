#pragma once

#include <chrono>
#include <cstddef>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/message_codec.hpp"
#include "simulation/simulated_self_test.hpp"

namespace cvc::simulation {

// Restarts the self-test of one simulated unit when BIT_REQUEST names it (ADR 0016). The central computer
// names the unit in every BIT_REQUEST until the unit reports Running, so the self-test restarts once, when
// the unit is first named, not in every message.
class CSimulatedBitListener final {
public:
    explicit CSimulatedBitListener(comm::EBitTarget target) noexcept;

    // Takes one received frame; returns whether it was a BIT_REQUEST. A frame that fails the E2E check as
    // corrupted or repeated is ignored.
    bool onFrame(const comm::SCanFrame& frame, CSimulatedSelfTest& selfTest) noexcept;

private:
    comm::EBitTarget target_;
    comm::CE2eReceiver e2e_{comm::SBitRequest::kId};
    bool named_ = false;  // The last accepted BIT_REQUEST named this unit.
};

// Bounds the frames a simulated unit reads in one step, so a flood cannot hold it.
inline constexpr std::size_t kMaxFramesPerStep = 64U;

// Reads the frames waiting on the bus, at most kMaxFramesPerStep, without waiting: each BIT_REQUEST goes to
// the listener, every other frame to onFrame.
template <typename TOnFrame>
void readFrames(comm::ICanBus& bus, CSimulatedBitListener& listener, CSimulatedSelfTest& selfTest,
                TOnFrame onFrame) noexcept {
    comm::SReceivedFrame received{};
    for (std::size_t read = 0U; read < kMaxFramesPerStep; ++read) {
        if (bus.receive(received, std::chrono::milliseconds(0)) != comm::EReceiveResult::kReceived) {
            return;
        }
        if (!listener.onFrame(received.frame, selfTest)) {
            onFrame(received.frame);
        }
    }
}

}  // namespace cvc::simulation
