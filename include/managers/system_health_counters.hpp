#pragma once

#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/can_rx_thread.hpp"
#include "comm/interface_status.hpp"
#include "core/scheduler.hpp"
#include "managers/health_counters.hpp"

namespace cvc::managers {

// The health counters of the running system: scheduler overruns, frames lost by the bus and the receive
// thread, the interface status and the bus-off state. Read on the logic thread, inside the cycle.
class CSystemHealthCounters final : public IHealthCounters {
public:
    CSystemHealthCounters(const core::CCyclicScheduler& scheduler, const comm::ICanBus& bus,
                          const comm::CCanRxThread& rxThread, const comm::CInterfaceStatus& interfaceStatus) noexcept;

    CSystemHealthCounters(const CSystemHealthCounters&) = delete;
    CSystemHealthCounters& operator=(const CSystemHealthCounters&) = delete;
    CSystemHealthCounters(CSystemHealthCounters&&) = delete;
    CSystemHealthCounters& operator=(CSystemHealthCounters&&) = delete;
    ~CSystemHealthCounters() override = default;

    [[nodiscard]]
    std::uint64_t overruns() const noexcept override;

    // Frames dropped by the bus component (SW_CAN_013) and by the receive thread (SW_CANRX_004).
    [[nodiscard]]
    std::uint64_t receiveLosses() const noexcept override;

    [[nodiscard]]
    bool interfaceLost() const noexcept override;

    [[nodiscard]]
    bool busOff() const noexcept override;

private:
    const core::CCyclicScheduler& scheduler_;
    const comm::ICanBus& bus_;
    const comm::CCanRxThread& rxThread_;
    const comm::CInterfaceStatus& interfaceStatus_;
};

}  // namespace cvc::managers
