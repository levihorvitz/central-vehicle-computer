#pragma once

#include <cstddef>
#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/e2e_sender.hpp"
#include "core/task.hpp"
#include "simulation/simulated_bit_listener.hpp"
#include "simulation/simulated_self_test.hpp"

namespace cvc::simulation {

// The lighting unit of the simulated car. In each step it reads every waiting frame, applies each
// LIGHT_COMMAND that passes the E2E check, and sends LIGHT_STATUS, E2E-protected, with its lights.
// Without commands it keeps the last commanded state. Runs its self-test again when BIT_REQUEST names it.
class CSimulatedLightingUnit final : public core::ITask {
public:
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

    // Makes every self-test report Failed once it has run, to show the central computer's reaction.
    void setSelfTestFailing(bool failing) noexcept;

    [[nodiscard]]
    bool isSelfTestFailing() const noexcept;

    // Nothing to prepare; returns true (ADR 0020).
    [[nodiscard]]
    bool init() noexcept override;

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
    CSimulatedSelfTest selfTest_;
    CSimulatedBitListener bitListener_{comm::EBitTarget::kLighting};
};

}  // namespace cvc::simulation
