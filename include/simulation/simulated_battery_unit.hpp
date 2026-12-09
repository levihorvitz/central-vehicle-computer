#pragma once

#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/message_codec.hpp"
#include "comm/message_sender.hpp"
#include "core/task.hpp"
#include "simulation/simulated_bit_listener.hpp"
#include "simulation/simulated_self_test.hpp"

namespace cvc::simulation {

// The battery unit of the simulated car: sends BATTERY_STATUS, E2E-protected, once per step, with the
// voltage last set. Runs its self-test again when BIT_REQUEST names it.
class CSimulatedBatteryUnit final : public core::ITask {
public:
    static constexpr float kNormalVoltageV = 12.6F;

    explicit CSimulatedBatteryUnit(comm::ICanBus& bus) noexcept;

    CSimulatedBatteryUnit(const CSimulatedBatteryUnit&) = delete;
    CSimulatedBatteryUnit& operator=(const CSimulatedBatteryUnit&) = delete;
    CSimulatedBatteryUnit(CSimulatedBatteryUnit&&) = delete;
    CSimulatedBatteryUnit& operator=(CSimulatedBatteryUnit&&) = delete;
    ~CSimulatedBatteryUnit() override = default;

    void setVoltageV(float voltageV) noexcept;

    [[nodiscard]]
    float voltageV() const noexcept;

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
    comm::ICanBus& bus_;
    comm::CMessageSender<comm::SBatteryStatus> sender_;
    float voltageV_ = kNormalVoltageV;
    CSimulatedSelfTest selfTest_;
    CSimulatedBitListener bitListener_{comm::EBitTarget::kBattery};
};

}  // namespace cvc::simulation
