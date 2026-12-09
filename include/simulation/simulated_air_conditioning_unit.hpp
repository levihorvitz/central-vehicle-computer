#pragma once

#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/message_codec.hpp"
#include "comm/message_sender.hpp"
#include "core/task.hpp"
#include "simulation/simulated_bit_listener.hpp"
#include "simulation/simulated_self_test.hpp"

namespace cvc::simulation {

// The air conditioning unit of the simulated car. In each step it reads the waiting frames, applies each
// AC_COMMAND that passes the E2E check, runs the compressor when the A/C is switched on and the central
// computer allows it, and sends AC_STATUS, E2E-protected. The cabin cools while the compressor runs and warms
// otherwise. A forced compressor ignores the command, to show the central computer's reaction. Runs its
// self-test again when BIT_REQUEST names it.
class CSimulatedAirConditioningUnit final : public core::ITask {
public:
    static constexpr float kWarmCabinDegC = 30.0F;
    static constexpr float kCoolCabinDegC = 20.0F;
    static constexpr float kCabinStepDegC = 0.05F;  // Per step: 2.5 degC per second.

    explicit CSimulatedAirConditioningUnit(comm::ICanBus& bus) noexcept;

    CSimulatedAirConditioningUnit(const CSimulatedAirConditioningUnit&) = delete;
    CSimulatedAirConditioningUnit& operator=(const CSimulatedAirConditioningUnit&) = delete;
    CSimulatedAirConditioningUnit(CSimulatedAirConditioningUnit&&) = delete;
    CSimulatedAirConditioningUnit& operator=(CSimulatedAirConditioningUnit&&) = delete;
    ~CSimulatedAirConditioningUnit() override = default;

    // The driver's A/C switch; on at start.
    void setSwitchedOn(bool on) noexcept;

    [[nodiscard]]
    bool isSwitchedOn() const noexcept;

    // Runs the compressor whatever the command says.
    void setCompressorForced(bool forced) noexcept;

    [[nodiscard]]
    bool isCompressorForced() const noexcept;

    [[nodiscard]]
    bool compressorOn() const noexcept;

    [[nodiscard]]
    bool compressorAllowed() const noexcept;

    [[nodiscard]]
    float cabinTempDegC() const noexcept;

    void setSelfTestFailing(bool failing) noexcept;

    [[nodiscard]]
    bool isSelfTestFailing() const noexcept;

    [[nodiscard]]
    std::uint64_t failedSends() const noexcept;

    // Nothing to prepare; returns true (ADR 0020).
    [[nodiscard]]
    bool init() noexcept override;

    void step() noexcept override;

private:
    void handleCommand(const comm::SCanFrame& frame) noexcept;

    comm::ICanBus& bus_;
    comm::CMessageSender<comm::SAcStatus> sender_;
    comm::CE2eReceiver commandE2e_{comm::SAcCommand::kId};
    bool switchedOn_ = true;
    bool compressorForced_ = false;
    bool compressorAllowed_ = false;  // As in the last accepted AC_COMMAND; not allowed before one.
    bool compressorOn_ = false;
    float cabinTempDegC_ = kWarmCabinDegC;
    CSimulatedSelfTest selfTest_;
    CSimulatedBitListener bitListener_{comm::EBitTarget::kAirConditioning};
};

}  // namespace cvc::simulation
