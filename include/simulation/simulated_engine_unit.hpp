#pragma once

#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/message_codec.hpp"
#include "core/task.hpp"
#include "simulation/simulated_bit_listener.hpp"
#include "simulation/simulated_self_test.hpp"

namespace cvc::simulation {

// The engine unit of the simulated car: sends ENGINE_STATUS, E2E-protected, once per step, with the
// values last set. Sending can be stopped to show how the central computer handles a silent unit. Runs its
// self-test again when BIT_REQUEST names it.
class CSimulatedEngineUnit final : public core::ITask {
public:
    explicit CSimulatedEngineUnit(comm::ICanBus& bus) noexcept;

    CSimulatedEngineUnit(const CSimulatedEngineUnit&) = delete;
    CSimulatedEngineUnit& operator=(const CSimulatedEngineUnit&) = delete;
    CSimulatedEngineUnit(CSimulatedEngineUnit&&) = delete;
    CSimulatedEngineUnit& operator=(CSimulatedEngineUnit&&) = delete;
    ~CSimulatedEngineUnit() override = default;

    void setEngineState(comm::EEngineState state) noexcept;

    [[nodiscard]]
    comm::EEngineState engineState() const noexcept;

    // A value outside the DBC range is not sent; the step counts a failed send instead.
    void setEngineSpeedRpm(float speedRpm) noexcept;

    [[nodiscard]]
    float engineSpeedRpm() const noexcept;

    // A value outside the DBC range is not sent; the step counts a failed send instead.
    void setCoolantTempDegC(float temperatureDegC) noexcept;

    [[nodiscard]]
    float coolantTempDegC() const noexcept;

    void setSending(bool sending) noexcept;

    [[nodiscard]]
    bool isSending() const noexcept;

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
    static constexpr float kAmbientTempDegC = 20.0F;

    comm::ICanBus& bus_;
    comm::CE2eSender e2e_;
    comm::EEngineState state_ = comm::EEngineState::kOff;
    float speedRpm_ = 0.0F;
    float coolantTempDegC_ = kAmbientTempDegC;
    bool sending_ = true;
    std::uint64_t failedSends_ = 0U;
    CSimulatedSelfTest selfTest_;
    CSimulatedBitListener bitListener_{comm::EBitTarget::kEngine};
};

}  // namespace cvc::simulation
