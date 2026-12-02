#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/e2e_sender.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/manager_base.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"

namespace cvc::managers {

// Monitors LIGHT_STATUS and the lighting unit's faults, and sends LIGHT_COMMAND every cycle, with the
// brake lights requested from the brake unit's status. Runs after the brakes manager in the cycle.
class CLightingManager final : public CManagerBase {
public:
    // The fault table: fault i is bit i of SUnitFaults::activeFaults, with severity kFaultSeverities[i].
    static constexpr std::size_t kBrakeLightBulbFault = 0U;  // [SW_LGT_007]
    static constexpr std::size_t kCommandNotFollowed = 1U;   // [SW_LGT_009]
    static constexpr std::array<faults::EFaultSeverity, 2U> kFaultSeverities{faults::EFaultSeverity::kDegraded,
                                                                             faults::EFaultSeverity::kDegraded};
    static constexpr faults::EFaultSeverity kSilenceSeverity = faults::EFaultSeverity::kDegraded;  // [SW_LGT_006]

    CLightingManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                     const shared_buffer::CStatusEntry<shared_buffer::SBrakeUnitStatus>& brakeUnit, comm::ICanBus& bus,
                     comm::CInterfaceStatus& interfaceStatus,
                     shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faults) noexcept;

    CLightingManager(const CLightingManager&) = delete;
    CLightingManager& operator=(const CLightingManager&) = delete;
    CLightingManager(CLightingManager&&) = delete;
    CLightingManager& operator=(CLightingManager&&) = delete;
    ~CLightingManager() override = default;

    // [SW_LGT_004]
    [[nodiscard]]
    std::uint64_t failedSends() const noexcept;

private:
    [[nodiscard]]
    bool onInit() noexcept override;

    // [SW_LGT_008]
    void onMessage(const comm::TPayload& payload) noexcept override;

    // [SW_LGT_001] [SW_LGT_002] [SW_LGT_003] [SW_LGT_004] [SW_LGT_005]
    void onCycle() noexcept override;

    // [SW_LGT_007] [SW_LGT_009]
    [[nodiscard]]
    bool isFaultConditionPresent(std::size_t fault) const noexcept override;

    [[nodiscard]]
    bool brakeLightsRequested() const noexcept;

    void sendCommand(bool brakeLightsOn) noexcept;

    const shared_buffer::CStatusEntry<shared_buffer::SBrakeUnitStatus>& brakeUnit_;
    comm::ICanBus& bus_;
    comm::CInterfaceStatus& interfaceStatus_;
    comm::CE2eSender commandE2e_;
    std::uint64_t failedSends_ = 0U;
    comm::SLightStatus latest_{};
    bool hasMessage_ = false;
    bool lastRequested_ = true;  // The brake lights request of the last LIGHT_COMMAND built.
};

}  // namespace cvc::managers
