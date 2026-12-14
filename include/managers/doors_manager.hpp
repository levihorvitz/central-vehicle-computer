#pragma once

#include <array>
#include <cstddef>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/manager_base.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/door_unit_status.hpp"
#include "shared_buffer/event_reader.hpp"
#include "shared_buffer/status_reader.hpp"
#include "shared_buffer/status_writer.hpp"
#include "shared_buffer/unit_faults.hpp"

namespace cvc::managers {

// Receives DOOR_STATUS, publishes which doors are open, and warns of a door open while the vehicle moves.
// Runs after the brakes manager in the cycle, for the vehicle speed of the same cycle.
class CDoorsManager final : public CManagerBase {
public:
    // The fault table: fault i is bit i of SUnitFaults::activeFaults, with severity kFaultSeverities[i].
    static constexpr std::size_t kDoorOpenWhileMoving = 0U;  // [SW_DOR_003]
    static constexpr std::array<faults::EFaultSeverity, 1U> kFaultSeverities{faults::EFaultSeverity::kWarning};
    static constexpr faults::EFaultSeverity kSilenceSeverity = faults::EFaultSeverity::kWarning;  // [SW_DOR_002]
    static constexpr float kMovingSpeedKmh = 5.0F;                                                // [SW_DOR_003]

    CDoorsManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                  shared_buffer::CStatusReader<shared_buffer::SBrakeUnitStatus> brakeUnitReader,
                  shared_buffer::CStatusWriter<shared_buffer::SDoorUnitStatus> statusWriter,
                  shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
                  shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept;

    CDoorsManager(const CDoorsManager&) = delete;
    CDoorsManager& operator=(const CDoorsManager&) = delete;
    CDoorsManager(CDoorsManager&&) = delete;
    CDoorsManager& operator=(CDoorsManager&&) = delete;
    ~CDoorsManager() override = default;

private:
    [[nodiscard]]
    bool onInit() noexcept override;

    // [SW_DOR_004]
    void onMessage(const comm::TPayload& payload) noexcept override;

    // [SW_DOR_001]
    void onCycle() noexcept override;

    // [SW_DOR_003]
    [[nodiscard]]
    bool isFaultConditionPresent(std::size_t fault) const noexcept override;

    shared_buffer::CStatusReader<shared_buffer::SBrakeUnitStatus> brakeUnitReader_;
    shared_buffer::CStatusWriter<shared_buffer::SDoorUnitStatus> statusWriter_;
    shared_buffer::SDoorUnitStatus current_{};  // Published in this cycle; the fault conditions read it.
    comm::SDoorStatus latest_{};
    bool hasMessage_ = false;
};

}  // namespace cvc::managers
