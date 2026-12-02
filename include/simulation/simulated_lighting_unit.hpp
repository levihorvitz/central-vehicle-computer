#pragma once

#include <cstddef>
#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/e2e_sender.hpp"
#include "core/task.hpp"
#include "simulation/simulated_power_on_bit.hpp"

namespace cvc::simulation {

// The lighting unit of the simulated car. In each step it reads every waiting frame, applies each
// LIGHT_COMMAND that passes the E2E check, and sends LIGHT_STATUS, E2E-protected, with its lights.
// Without commands it keeps the last commanded state.
class CSimulatedLightingUnit final : public core::ITask {
public:
    // Bounds the frames read in one step, so a flood cannot hold the unit.
    static constexpr std::size_t kMaxFramesPerStep = 64U;

    explicit CSimulatedLightingUnit(comm::ICanBus& bus) noexcept;

    CSimulatedLightingUnit(const CSimulatedLightingUnit&) = delete;
    CSimulatedLightingUnit& operator=(const CSimulatedLightingUnit&) = delete;
    CSimulatedLightingUnit(CSimulatedLightingUnit&&) = delete;
    CSimulatedLightingUnit& operator=(CSimulatedLightingUnit&&) = delete;
    ~CSimulatedLightingUnit() override = default;

    [[nodiscard]]
    bool brakeLightsOn() const noexcept;

    // LIGHT_COMMAND frames dropped by the E2E check or for a wrong DLC.
    [[nodiscard]]
    std::uint64_t rejectedCommands() const noexcept;

    [[nodiscard]]
    std::uint64_t failedSends() const noexcept;

    // Makes the power-on self-test report Failed once it has run, to show the central computer's reaction.
    void setPowerOnBitFailing(bool failing) noexcept;

    [[nodiscard]]
    bool isPowerOnBitFailing() const noexcept;

    void step() noexcept override;

private:
    void handleCommand(const comm::SCanFrame& frame) noexcept;
    void sendStatus() noexcept;

    comm::ICanBus& bus_;
    comm::CE2eReceiver commandE2e_;
    comm::CE2eSender statusE2e_;
    bool brakeLightsOn_ = false;
    std::uint64_t rejectedCommands_ = 0U;
    std::uint64_t failedSends_ = 0U;
    CSimulatedPowerOnBit powerOnBit_;
};

}  // namespace cvc::simulation
