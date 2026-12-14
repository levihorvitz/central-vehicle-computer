#pragma once

#include <array>
#include <cstddef>

#include "comm/can_rx_dispatcher.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/manager_base.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/engine_unit_status.hpp"
#include "shared_buffer/event_reader.hpp"
#include "shared_buffer/status_writer.hpp"
#include "shared_buffer/unit_faults.hpp"

namespace cvc::managers {

// Receives ENGINE_STATUS, publishes the engine unit's status for the other managers, and monitors the
// engine's faults.
class CEngineManager final : public CManagerBase {
public:
    // The fault table: fault i is bit i of SUnitFaults::activeFaults, with severity kFaultSeverities[i].
    static constexpr std::size_t kEngineFaultReported = 0U;  // [SW_ENG_004]
    static constexpr std::size_t kCoolantTempHigh = 1U;      // [SW_ENG_005]
    static constexpr std::size_t kImplausibleSpeed = 2U;     // [SW_ENG_007]
    static constexpr std::array<faults::EFaultSeverity, 3U> kFaultSeverities{
        faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kWarning};
    static constexpr faults::EFaultSeverity kSilenceSeverity = faults::EFaultSeverity::kCritical;  // [SW_ENG_003]
    static constexpr float kCoolantTempHighDegC = 110.0F;                                          // [SW_ENG_005]

    CEngineManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                   shared_buffer::CStatusWriter<shared_buffer::SEngineUnitStatus> statusWriter,
                   shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
                   shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept;

    CEngineManager(const CEngineManager&) = delete;
    CEngineManager& operator=(const CEngineManager&) = delete;
    CEngineManager(CEngineManager&&) = delete;
    CEngineManager& operator=(CEngineManager&&) = delete;
    ~CEngineManager() override = default;

private:
    [[nodiscard]]
    bool onInit() noexcept override;

    // [SW_ENG_006]
    void onMessage(const comm::TPayload& payload) noexcept override;

    // [SW_ENG_001] [SW_ENG_002]
    void onCycle() noexcept override;

    // [SW_ENG_004] [SW_ENG_005] [SW_ENG_007]
    [[nodiscard]]
    bool isFaultConditionPresent(std::size_t fault) const noexcept override;

    shared_buffer::CStatusWriter<shared_buffer::SEngineUnitStatus> statusWriter_;
    shared_buffer::SEngineUnitStatus current_{};  // Published in this cycle; the fault conditions read it.
    comm::SEngineStatus latest_{};
    bool hasMessage_ = false;
};

}  // namespace cvc::managers
