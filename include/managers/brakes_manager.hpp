#pragma once

#include <array>
#include <cstddef>

#include "comm/can_rx_dispatcher.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/manager_base.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/event_reader.hpp"
#include "shared_buffer/status_writer.hpp"
#include "shared_buffer/unit_faults.hpp"

namespace cvc::managers {

// Receives BRAKE_STATUS, publishes the brake unit's status for the other managers, and monitors the
// brake unit's faults.
class CBrakesManager final : public CManagerBase {
public:
    // The fault table: fault i is bit i of SUnitFaults::activeFaults, with severity kFaultSeverities[i].
    static constexpr std::size_t kAbsFault = 0U;             // [SW_BRK_004]
    static constexpr std::size_t kImplausiblePressure = 1U;  // [SW_BRK_006]
    static constexpr std::array<faults::EFaultSeverity, 2U> kFaultSeverities{faults::EFaultSeverity::kDegraded,
                                                                             faults::EFaultSeverity::kWarning};
    static constexpr float kPressedMinPressureBar = 1.0F;                                          // [SW_BRK_006]
    static constexpr float kReleasedMaxPressureBar = 5.0F;                                         // [SW_BRK_006]
    static constexpr faults::EFaultSeverity kSilenceSeverity = faults::EFaultSeverity::kCritical;  // [SW_BRK_003]

    CBrakesManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                   shared_buffer::CStatusWriter<shared_buffer::SBrakeUnitStatus> statusWriter,
                   shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
                   shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept;

    CBrakesManager(const CBrakesManager&) = delete;
    CBrakesManager& operator=(const CBrakesManager&) = delete;
    CBrakesManager(CBrakesManager&&) = delete;
    CBrakesManager& operator=(CBrakesManager&&) = delete;
    ~CBrakesManager() override = default;

private:
    [[nodiscard]]
    bool onInit() noexcept override;

    // [SW_BRK_005]
    void onMessage(const comm::TPayload& payload) noexcept override;

    // [SW_BRK_001] [SW_BRK_007]
    void onCycle() noexcept override;

    // [SW_BRK_004] [SW_BRK_006]
    [[nodiscard]]
    bool isFaultConditionPresent(std::size_t fault) const noexcept override;

    shared_buffer::CStatusWriter<shared_buffer::SBrakeUnitStatus> statusWriter_;
    comm::SBrakeStatus latest_{};
    bool hasMessage_ = false;
};

}  // namespace cvc::managers
