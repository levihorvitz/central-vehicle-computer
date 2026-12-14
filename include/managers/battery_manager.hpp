#pragma once

#include <array>
#include <cstddef>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/manager_base.hpp"
#include "shared_buffer/battery_unit_status.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/event_reader.hpp"
#include "shared_buffer/status_writer.hpp"
#include "shared_buffer/unit_faults.hpp"

namespace cvc::managers {

// Receives BATTERY_STATUS, publishes the battery voltage for the other managers, and monitors the battery's
// faults.
class CBatteryManager final : public CManagerBase {
public:
    // The fault table: fault i is bit i of SUnitFaults::activeFaults, with severity kFaultSeverities[i].
    static constexpr std::size_t kVoltageLow = 0U;   // [SW_BAT_003]
    static constexpr std::size_t kVoltageHigh = 1U;  // [SW_BAT_004]
    static constexpr std::array<faults::EFaultSeverity, 2U> kFaultSeverities{faults::EFaultSeverity::kWarning,
                                                                             faults::EFaultSeverity::kDegraded};
    static constexpr faults::EFaultSeverity kSilenceSeverity = faults::EFaultSeverity::kWarning;  // [SW_BAT_002]
    static constexpr float kVoltageLowV = 11.8F;                                                  // [SW_BAT_003]
    static constexpr float kVoltageHighV = 15.0F;                                                 // [SW_BAT_004]

    CBatteryManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                    shared_buffer::CStatusWriter<shared_buffer::SBatteryUnitStatus> statusWriter,
                    shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
                    shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept;

    CBatteryManager(const CBatteryManager&) = delete;
    CBatteryManager& operator=(const CBatteryManager&) = delete;
    CBatteryManager(CBatteryManager&&) = delete;
    CBatteryManager& operator=(CBatteryManager&&) = delete;
    ~CBatteryManager() override = default;

private:
    [[nodiscard]]
    bool onInit() noexcept override;

    // [SW_BAT_005]
    void onMessage(const comm::TPayload& payload) noexcept override;

    // [SW_BAT_001]
    void onCycle() noexcept override;

    // [SW_BAT_003] [SW_BAT_004]
    [[nodiscard]]
    bool isFaultConditionPresent(std::size_t fault) const noexcept override;

    shared_buffer::CStatusWriter<shared_buffer::SBatteryUnitStatus> statusWriter_;
    shared_buffer::SBatteryUnitStatus current_{};  // Published in this cycle; the fault conditions read it.
    comm::SBatteryStatus latest_{};
    bool hasMessage_ = false;
};

}  // namespace cvc::managers
