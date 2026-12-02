#include "managers/vehicle_state_manager.hpp"

#include <cassert>
#include <optional>

#include "app/system_config.hpp"
#include "comm/can_frame.hpp"
#include "comm/message_codec.hpp"
#include "faults/fault_severity.hpp"

namespace cvc::managers {

using faults::EFaultSeverity;
using shared_buffer::EVehicleState;

namespace {

[[nodiscard]]
comm::EVehicleState toMessage(EVehicleState state) noexcept {
    switch (state) {
        case EVehicleState::kStarting:
            return comm::EVehicleState::kStarting;
        case EVehicleState::kNormal:
            return comm::EVehicleState::kNormal;
        case EVehicleState::kLimited:
            return comm::EVehicleState::kLimited;
        case EVehicleState::kSafe:
            return comm::EVehicleState::kSafe;
    }
    return comm::EVehicleState::kSafe;
}

}  // namespace

CVehicleStateManager::CVehicleStateManager(core::IClock& clock, shared_buffer::CStatusEntry<EVehicleState>& state,
                                           comm::ICanBus& bus, comm::CInterfaceStatus& interfaceStatus) noexcept
    : clock_(clock), state_(state), bus_(bus), interfaceStatus_(interfaceStatus), e2e_(comm::SVehicleState::kId) {}

bool CVehicleStateManager::addUnit(const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faults) noexcept {
    if (started_ || unitCount_ == kMaxUnits) {
        return false;
    }
    units_[unitCount_] = &faults;
    ++unitCount_;
    return true;
}

bool CVehicleStateManager::init() noexcept {
    e2e_ = comm::CE2eSender(comm::SVehicleState::kId);
    failedSends_ = 0U;
    initTime_ = clock_.now();
    initialized_ = true;
    return true;
}

void CVehicleStateManager::step() noexcept {
    assert(initialized_ && "step() called before init() (ADR 0009)");
    started_ = true;

    const EVehicleState state = decide();
    state_.publish(state);
    send(state);
}

std::uint64_t CVehicleStateManager::failedSends() const noexcept {
    return failedSends_;
}

// The faults active now decide the state, so Limited is left only when no Degraded fault is active
// (SYS_STATE_004), and Safe is kept while a Critical fault is active (SYS_STATE_005).
EVehicleState CVehicleStateManager::decide() const noexcept {
    std::optional<EFaultSeverity> highest;
    bool allPassed = true;
    for (std::size_t i = 0U; i < unitCount_; ++i) {
        const shared_buffer::SUnitFaults& unit = units_[i]->value();
        if (unit.highestSeverity.has_value() && (!highest.has_value() || *unit.highestSeverity > *highest)) {
            highest = unit.highestSeverity;
        }
        allPassed = allPassed && unit.powerOnBitPassed;
    }

    if (highest == EFaultSeverity::kCritical) {
        return EVehicleState::kSafe;
    }
    if (highest == EFaultSeverity::kDegraded) {
        return EVehicleState::kLimited;
    }
    // Starting ends when every unit has passed its power-on BIT (ADR 0009). A unit that has not passed by the
    // end of the start-up time is a fault by then (SW_MGR_011), which decides the state.
    const bool starting = !allPassed && clock_.now() - initTime_ < app::kVehicleStartupTime;
    return starting ? EVehicleState::kStarting : EVehicleState::kNormal;
}

void CVehicleStateManager::send(EVehicleState state) noexcept {
    comm::SVehicleState message;
    message.vehicleState = toMessage(state);

    comm::SCanFrame frame;
    frame.id = comm::SVehicleState::kId;
    frame.dlc = comm::kMaxCanDlc;
    if (comm::encode(message, frame.data) != comm::EEncodeResult::kOk) {
        ++failedSends_;
        return;
    }
    e2e_.protect(frame.data);

    switch (bus_.send(frame)) {
        case comm::ESendResult::kAccepted:
            return;
        case comm::ESendResult::kInterfaceLost:
            interfaceStatus_.markLost();
            break;
        case comm::ESendResult::kNotOpen:
        case comm::ESendResult::kInvalidFrame:
        case comm::ESendResult::kNotPermitted:
        case comm::ESendResult::kBufferFull:
            break;
    }
    ++failedSends_;
}

}  // namespace cvc::managers
