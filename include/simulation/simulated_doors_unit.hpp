#pragma once

#include <cstddef>
#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/message_codec.hpp"
#include "comm/message_sender.hpp"
#include "core/task.hpp"
#include "simulation/simulated_bit_listener.hpp"
#include "simulation/simulated_self_test.hpp"

namespace cvc::simulation {

// The door unit of the simulated car: sends DOOR_STATUS, E2E-protected, once per step, with which doors are
// open. Runs its self-test again when BIT_REQUEST names it.
class CSimulatedDoorsUnit final : public core::ITask {
public:
    static constexpr std::size_t kDoorCount = 4U;  // Driver, passenger, rear left, rear right.

    explicit CSimulatedDoorsUnit(comm::ICanBus& bus) noexcept;

    CSimulatedDoorsUnit(const CSimulatedDoorsUnit&) = delete;
    CSimulatedDoorsUnit& operator=(const CSimulatedDoorsUnit&) = delete;
    CSimulatedDoorsUnit(CSimulatedDoorsUnit&&) = delete;
    CSimulatedDoorsUnit& operator=(CSimulatedDoorsUnit&&) = delete;
    ~CSimulatedDoorsUnit() override = default;

    // door: 0 driver, 1 passenger, 2 rear left, 3 rear right; another value is ignored.
    void setDoorOpen(std::size_t door, bool open) noexcept;

    [[nodiscard]]
    bool isDoorOpen(std::size_t door) const noexcept;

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
    comm::CMessageSender<comm::SDoorStatus> sender_;
    std::uint8_t openDoors_ = 0U;  // Bit i: door i is open.
    CSimulatedSelfTest selfTest_;
    CSimulatedBitListener bitListener_{comm::EBitTarget::kDoors};
};

}  // namespace cvc::simulation
