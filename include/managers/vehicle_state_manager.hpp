#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/interface_status.hpp"
#include "core/clock.hpp"
#include "core/task.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "shared_buffer/vehicle_state.hpp"

namespace cvc::managers {

// Decides the vehicle state from the faults of every unit, publishes it, and sends VEHICLE_STATE every
// cycle. Runs after the reporting managers and before the reacting ones (ADR 0002). It has no status
// message of its own, so it is a task, not a CManagerBase.
class CVehicleStateManager final : public core::ITask {
public:
    static constexpr std::size_t kMaxUnits = 8U;  // [SW_VSM_006]

    CVehicleStateManager(core::IClock& clock, shared_buffer::CStatusEntry<shared_buffer::EVehicleState>& state,
                         comm::ICanBus& bus, comm::CInterfaceStatus& interfaceStatus) noexcept;

    CVehicleStateManager(const CVehicleStateManager&) = delete;
    CVehicleStateManager& operator=(const CVehicleStateManager&) = delete;
    CVehicleStateManager(CVehicleStateManager&&) = delete;
    CVehicleStateManager& operator=(CVehicleStateManager&&) = delete;
    ~CVehicleStateManager() override = default;

    // Adds the published faults of one unit; call before the first step(). Returns false without side
    // effects when kMaxUnits units are already added or a step has run.
    // [SW_VSM_006]
    [[nodiscard]]
    bool addUnit(const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faults) noexcept;

    // Call before the first step(), and again to restart (ADR 0009); starts the start-up time.
    // [SW_VSM_002]
    [[nodiscard]]
    bool init() noexcept;

    // [SW_VSM_001] [SW_VSM_002] [SW_VSM_003] [SW_VSM_004] [SW_VSM_005]
    void step() noexcept override;

    // [SW_VSM_004]
    [[nodiscard]]
    std::uint64_t failedSends() const noexcept;

private:
    [[nodiscard]]
    shared_buffer::EVehicleState decide() const noexcept;

    void send(shared_buffer::EVehicleState state) noexcept;

    core::IClock& clock_;
    shared_buffer::CStatusEntry<shared_buffer::EVehicleState>& state_;
    comm::ICanBus& bus_;
    comm::CInterfaceStatus& interfaceStatus_;
    comm::CE2eSender e2e_;
    std::array<const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>*, kMaxUnits> units_{};
    std::size_t unitCount_ = 0U;
    core::TTimePoint initTime_{};
    std::uint64_t failedSends_ = 0U;
    bool initialized_ = false;
    bool started_ = false;
};

}  // namespace cvc::managers
