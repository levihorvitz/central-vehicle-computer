#pragma once

#include "comm/can_rx_dispatcher.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "managers/manager_base.hpp"
#include "shared_buffer/engine_unit_status.hpp"
#include "shared_buffer/status_entry.hpp"

namespace cvc::managers {

// Receives ENGINE_STATUS and publishes the engine unit's status for the other managers.
class CEngineManager final : public CManagerBase {
public:
    CEngineManager(core::IClock& clock, comm::CCanRxDispatcher& dispatcher,
                   shared_buffer::CStatusEntry<shared_buffer::SEngineUnitStatus>& status) noexcept;

    CEngineManager(const CEngineManager&) = delete;
    CEngineManager& operator=(const CEngineManager&) = delete;
    CEngineManager(CEngineManager&&) = delete;
    CEngineManager& operator=(CEngineManager&&) = delete;
    ~CEngineManager() override = default;

private:
    [[nodiscard]]
    bool onInit() noexcept override;

    void onMessage(const comm::TPayload& payload) noexcept override;

    // [SW_ENG_001] [SW_ENG_002]
    void onCycle() noexcept override;

    shared_buffer::CStatusEntry<shared_buffer::SEngineUnitStatus>& status_;
    comm::SEngineStatus latest_{};
    bool hasMessage_ = false;
};

}  // namespace cvc::managers
