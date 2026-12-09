#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "comm/message_sender.hpp"
#include "core/task.hpp"
#include "diagnostics/dtc.hpp"
#include "diagnostics/unit_dtcs.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"

namespace cvc::managers {

// Tells the dashboard which warning lamps to show and which faults are active: sends DASHBOARD_STATUS
// every cycle, with one entry of the active fault list in each message, in turn. A reacting manager: it
// runs after the vehicle state manager (ADR 0002). It has no status message of its own, so it is a task,
// not a CManagerBase.
class CDashboardManager final : public core::ITask {
public:
    static constexpr std::size_t kMaxUnits = 8U;        // [SW_DSH_005]
    static constexpr std::size_t kMaxActiveDtcs = 32U;  // The range of FaultCount in the ICD. [SW_DSH_003]

    CDashboardManager(comm::ICanBus& bus, comm::CInterfaceStatus& interfaceStatus) noexcept;

    CDashboardManager(const CDashboardManager&) = delete;
    CDashboardManager& operator=(const CDashboardManager&) = delete;
    CDashboardManager(CDashboardManager&&) = delete;
    CDashboardManager& operator=(CDashboardManager&&) = delete;
    ~CDashboardManager() override = default;

    // Adds the published faults of one unit and their DTCs; call before the first step(). Returns false
    // without side effects when kMaxUnits units are already added or a step has run.
    // [SW_DSH_005]
    [[nodiscard]]
    bool addUnit(const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faultsReader,
                 const diagnostics::SUnitDtcs& dtcs) noexcept;

    // Call before the first step(), and again to restart (ADR 0020).
    [[nodiscard]]
    bool init() noexcept override;

    // [SW_DSH_001] [SW_DSH_002] [SW_DSH_003] [SW_DSH_004]
    void step() noexcept override;

    // [SW_DSH_004]
    [[nodiscard]]
    std::uint64_t failedSends() const noexcept;

private:
    struct SUnit {
        const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>* faultsReader = nullptr;
        diagnostics::SUnitDtcs dtcs{};
    };

    void collectActiveDtcs() noexcept;
    void addActiveDtc(diagnostics::TDtcCode code) noexcept;

    comm::CMessageSender<comm::SDashboardStatus> sender_;
    std::array<SUnit, kMaxUnits> units_{};
    std::size_t unitCount_ = 0U;
    std::array<diagnostics::TDtcCode, kMaxActiveDtcs> activeDtcs_{};
    std::size_t activeDtcCount_ = 0U;
    std::size_t nextIndex_ = 0U;  // The entry of the active fault list to send next.
    bool initialized_ = false;
    bool started_ = false;
};

}  // namespace cvc::managers
