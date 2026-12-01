#pragma once

#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/e2e_sender.hpp"
#include "core/task.hpp"

namespace cvc::simulation {

// The brake unit of the simulated car: sends BRAKE_STATUS, E2E-protected, once per step.
// Sending can be stopped to show how the central computer handles a silent unit.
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

    void setSending(bool sending) noexcept;

    [[nodiscard]]
    bool isSending() const noexcept;

    [[nodiscard]]
    std::uint64_t failedSends() const noexcept;

    void step() noexcept override;

private:
    static constexpr float kPressedPressureBar = 40.0F;

    comm::ICanBus& bus_;
    comm::CE2eSender e2e_;
    bool pedalPressed_ = false;
    bool sending_ = true;
    std::uint64_t failedSends_ = 0U;
};

}  // namespace cvc::simulation
