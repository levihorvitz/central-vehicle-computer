#pragma once

#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/e2e_sender.hpp"
#include "core/task.hpp"
#include "simulation/simulated_bit_listener.hpp"
#include "simulation/simulated_self_test.hpp"

namespace cvc::simulation {

// The brake unit of the simulated car: sends BRAKE_STATUS, E2E-protected, once per step, with the pedal and
// the vehicle speed. Sending can be stopped to show how the central computer handles a silent unit. Runs its
// self-test again when BIT_REQUEST names it.
class CSimulatedBrakesUnit final : public core::ITask {
public:
    explicit CSimulatedBrakesUnit(comm::ICanBus& bus) noexcept;

    CSimulatedBrakesUnit(const CSimulatedBrakesUnit&) = delete;
    CSimulatedBrakesUnit& operator=(const CSimulatedBrakesUnit&) = delete;
    CSimulatedBrakesUnit(CSimulatedBrakesUnit&&) = delete;
    CSimulatedBrakesUnit& operator=(CSimulatedBrakesUnit&&) = delete;
    ~CSimulatedBrakesUnit() override = default;

    void setPedalPressed(bool pressed) noexcept;

    [[nodiscard]]
    bool pedalPressed() const noexcept;

    // The vehicle speed from the wheel speed sensors, sent in BRAKE_STATUS (0 to 300 km/h).
    void setSpeedKmh(float speedKmh) noexcept;

    [[nodiscard]]
    float speedKmh() const noexcept;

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
    static constexpr float kPressedPressureBar = 40.0F;

    comm::ICanBus& bus_;
    comm::CE2eSender e2e_;
    bool pedalPressed_ = false;
    bool sending_ = true;
    std::uint64_t failedSends_ = 0U;
    float speedKmh_ = 0.0F;
    CSimulatedSelfTest selfTest_;
    CSimulatedBitListener bitListener_{comm::EBitTarget::kBrakes};
};

}  // namespace cvc::simulation
