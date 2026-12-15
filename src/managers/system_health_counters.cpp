#include "managers/system_health_counters.hpp"

namespace cvc::managers {

CSystemHealthCounters::CSystemHealthCounters(const core::CCyclicScheduler& scheduler, const comm::ICanBus& bus,
                                             const comm::CCanRxThread& rxThread,
                                             const comm::CInterfaceStatus& interfaceStatus) noexcept
    : scheduler_(scheduler), bus_(bus), rxThread_(rxThread), interfaceStatus_(interfaceStatus) {}

std::uint64_t CSystemHealthCounters::overruns() const noexcept {
    return scheduler_.stats().overruns;
}

std::uint64_t CSystemHealthCounters::receiveLosses() const noexcept {
    return bus_.droppedFrames() + rxThread_.discardedFrames();
}

bool CSystemHealthCounters::interfaceLost() const noexcept {
    return interfaceStatus_.get() == comm::EInterfaceStatus::kLost;
}

bool CSystemHealthCounters::busOff() const noexcept {
    return bus_.isBusOff();
}

}  // namespace cvc::managers
