#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "comm/message_sender.hpp"
#include "core/clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/manager_base.hpp"
#include "shared_buffer/battery_unit_status.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/engine_unit_status.hpp"
#include "shared_buffer/event_reader.hpp"
#include "shared_buffer/status_reader.hpp"
#include "shared_buffer/status_writer.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "shared_buffer/vehicle_state.hpp"

namespace cvc::managers {

// Monitors AC_STATUS and the air conditioning unit's faults, and sends AC_COMMAND every cycle: the compressor
// may run only in Normal, with the engine running and the battery charged. Runs after the vehicle state
// manager in the cycle, for the vehicle state of the same cycle.
class CAirConditioningManager final : public CManagerBase {
public:
    // The fault table: fault i is bit i of SUnitFaults::activeFaults, with severity kFaultSeverities[i].
    static constexpr std::size_t kCompressorNotAllowed = 0U;  // [SW_AC_004]
    static constexpr std::array<faults::EFaultSeverity, 1U> kFaultSeverities{faults::EFaultSeverity::kWarning};
    static constexpr faults::EFaultSeverity kSilenceSeverity = faults::EFaultSeverity::kWarning;  // [SW_AC_003]
    static constexpr float kMinBatteryVoltageV = 12.0F;                                           // [SW_AC_001]

    CAirConditioningManager(
        core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
        shared_buffer::CStatusReader<shared_buffer::EVehicleState> vehicleStateReader,
        shared_buffer::CStatusReader<shared_buffer::SEngineUnitStatus> engineUnitReader,
        shared_buffer::CStatusReader<shared_buffer::SBatteryUnitStatus> batteryUnitReader, comm::ICanBus& bus,
        comm::CInterfaceStatus& interfaceStatus, shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
        shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept;

    CAirConditioningManager(const CAirConditioningManager&) = delete;
    CAirConditioningManager& operator=(const CAirConditioningManager&) = delete;
    CAirConditioningManager(CAirConditioningManager&&) = delete;
    CAirConditioningManager& operator=(CAirConditioningManager&&) = delete;
    ~CAirConditioningManager() override = default;

    // [SW_AC_002]
    [[nodiscard]]
    std::uint64_t failedSends() const noexcept;

private:
    [[nodiscard]]
    bool onInit() noexcept override;

    // [SW_AC_005]
    void onMessage(const comm::TPayload& payload) noexcept override;

    // [SW_AC_001] [SW_AC_002]
    void onCycle() noexcept override;

    // [SW_AC_004]
    [[nodiscard]]
    bool isFaultConditionPresent(std::size_t fault) const noexcept override;

    [[nodiscard]]
    bool compressorAllowed() const noexcept;

    shared_buffer::CStatusReader<shared_buffer::EVehicleState> vehicleStateReader_;
    shared_buffer::CStatusReader<shared_buffer::SEngineUnitStatus> engineUnitReader_;
    shared_buffer::CStatusReader<shared_buffer::SBatteryUnitStatus> batteryUnitReader_;
    comm::CMessageSender<comm::SAcCommand> commandSender_;
    comm::SAcStatus latest_{};
    bool hasMessage_ = false;
    bool lastAllowed_ = false;  // Sent in this cycle; the fault condition compares with it.
};

}  // namespace cvc::managers
