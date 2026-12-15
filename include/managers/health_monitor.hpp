#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

#include "core/clock.hpp"
#include "core/task.hpp"
#include "faults/fault_debouncer.hpp"
#include "faults/fault_severity.hpp"
#include "faults/unit_fault_severities.hpp"
#include "managers/health_counters.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/event_reader.hpp"
#include "shared_buffer/status_writer.hpp"
#include "shared_buffer/unit_faults.hpp"

namespace cvc::managers {

// The continuous BIT of the central computer itself: turns its health counters into faults, checked with the
// fault handling and published like a unit's faults, so the vehicle state manager treats them the same way.
class CHealthMonitor final : public core::ITask {
public:
    // The fault table: fault i is bit i of SUnitFaults::activeFaults. The severities come from the fault
    // configuration (ADR 0023), through setFaultSeverities(); the silence and self-test ones are not used.
    static constexpr std::size_t kInterfaceLost = 0U;         // [SW_HLT_001]
    static constexpr std::size_t kOverruns = 1U;              // [SW_HLT_002]
    static constexpr std::size_t kReceiveLosses = 2U;         // [SW_HLT_003]
    static constexpr std::size_t kInvalidConfiguration = 3U;  // [SW_HLT_007]
    static constexpr std::size_t kBusOff = 4U;                // [SW_HLT_008]
    static constexpr std::size_t kFaultCount = 5U;
    static constexpr std::uint64_t kMaxOverrunsPerWindow = 4U;           // [SW_HLT_002] 5 or more overruns are a fault.
    static constexpr core::TDuration kWindow = std::chrono::seconds(1);  // [SW_HLT_002] [SW_HLT_003]

    // clearRequestsReader: the clear requests of a diagnostic tool (SW_HLT_006).
    CHealthMonitor(core::IClock& clock, const IHealthCounters& counters,
                   shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
                   shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader) noexcept;

    CHealthMonitor(const CHealthMonitor&) = delete;
    CHealthMonitor& operator=(const CHealthMonitor&) = delete;
    CHealthMonitor(CHealthMonitor&&) = delete;
    CHealthMonitor& operator=(CHealthMonitor&&) = delete;
    ~CHealthMonitor() override = default;

    // Sets the severity of each fault of the fault table (ADR 0023). Call before init(); fails once the monitor
    // is initialised.
    [[nodiscard]]
    bool setFaultSeverities(const faults::SUnitFaultSeverities& severities) noexcept;

    // The fault configuration file was rejected at start-up: the defaults are in use. A condition of the rest
    // of the run (SW_HLT_007).
    void reportInvalidConfiguration() noexcept;

    // Call before the first step(), and again to restart (ADR 0020); every fault becomes inactive. Fails if the
    // fault severities were not set, or the clear requests reader is not connected (ADR 0022, ADR 0023).
    [[nodiscard]]
    bool init() noexcept override;

    // [SW_HLT_001] [SW_HLT_002] [SW_HLT_003] [SW_HLT_004] [SW_HLT_005] [SW_HLT_006] [SW_HLT_007] [SW_HLT_008]
    void step() noexcept override;

private:
    // Makes every fault inactive, the latched Critical one included.
    void resetFaults() noexcept;

    // At the end of each window, decides whether the counters grew too much during it.
    void updateWindow(core::TTimePoint now) noexcept;

    core::IClock& clock_;
    const IHealthCounters& counters_;
    shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter_;
    shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader_;
    faults::SUnitFaultSeverities severities_{};
    bool severitiesSet_ = false;
    std::array<faults::CFaultDebouncer, kFaultCount> debouncers_{};
    core::TTimePoint windowStart_{};
    std::uint64_t overrunsAtWindowStart_ = 0U;
    std::uint64_t lossesAtWindowStart_ = 0U;
    bool overrunCondition_ = false;
    bool lossCondition_ = false;
    bool invalidConfiguration_ = false;
    bool initialized_ = false;
};

}  // namespace cvc::managers
