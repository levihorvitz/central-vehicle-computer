#pragma once

#include "comm/can_rx_dispatcher.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "managers/manager_base.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/status_entry.hpp"

namespace cvc::managers {

// Receives BRAKE_STATUS and publishes the brake unit's status for the other managers.
class CBrakesManager final : public CManagerBase {
public:
    CBrakesManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                   shared_buffer::CStatusEntry<shared_buffer::SBrakeUnitStatus>& status) noexcept;

    CBrakesManager(const CBrakesManager&) = delete;
    CBrakesManager& operator=(const CBrakesManager&) = delete;
    CBrakesManager(CBrakesManager&&) = delete;
    CBrakesManager& operator=(CBrakesManager&&) = delete;
    ~CBrakesManager() override = default;

private:
    [[nodiscard]]
    bool onInit() noexcept override;

    void onMessage(const comm::TPayload& payload) noexcept override;

    // [SW_BRK_001] [SW_BRK_002]
    void onCycle() noexcept override;

    shared_buffer::CStatusEntry<shared_buffer::SBrakeUnitStatus>& status_;
    comm::SBrakeStatus latest_{};
    bool hasMessage_ = false;
};

}  // namespace cvc::managers
