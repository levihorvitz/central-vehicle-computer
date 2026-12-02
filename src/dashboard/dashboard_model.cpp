#include "dashboard/dashboard_model.hpp"

#include "comm/e2e.hpp"

namespace cvc::dashboard {

CDashboardModel::CDashboardModel() noexcept = default;

template <typename TMessage>
bool CDashboardModel::update(SReceived<TMessage>& received, const comm::SReceivedFrame& frame) noexcept {
    // A lost message only means that newer content arrived; corrupted or repeated content is not shown.
    const comm::EE2eResult result = received.e2e.check(frame.frame.data);
    if (result != comm::EE2eResult::kOk && result != comm::EE2eResult::kLost) {
        return false;
    }
    comm::decode(frame.frame.data, received.latest.message);
    received.latest.receivedAt = frame.timestamp;
    received.latest.seen = true;
    return true;
}

void CDashboardModel::onFrame(const comm::SReceivedFrame& received) noexcept {
    if (received.frame.dlc != comm::kMaxCanDlc) {
        return;
    }
    switch (received.frame.id) {
        case comm::SEngineStatus::kId:
            static_cast<void>(update(engineStatus_, received));
            break;
        case comm::SBrakeStatus::kId:
            static_cast<void>(update(brakeStatus_, received));
            break;
        case comm::SLightCommand::kId:
            static_cast<void>(update(lightCommand_, received));
            break;
        case comm::SLightStatus::kId:
            static_cast<void>(update(lightStatus_, received));
            break;
        case comm::SVehicleState::kId:
            static_cast<void>(update(vehicleState_, received));
            break;
        case comm::SBatteryStatus::kId:
            static_cast<void>(update(batteryStatus_, received));
            break;
        case comm::SDashboardStatus::kId:
            if (update(dashboardStatus_, received)) {
                updateFaultList(dashboardStatus_.latest.message);
            }
            break;
        default:
            break;
    }
}

// Each message carries the count and one entry. When the count changes, the entries received before
// may have moved, so they are dropped and the list fills again, one entry per message (SW_DSH_003).
void CDashboardModel::updateFaultList(const comm::SDashboardStatus& message) noexcept {
    if (!message.faultCount.has_value()) {
        return;
    }
    const auto count = static_cast<std::size_t>(*message.faultCount);
    if (count != faultCount_) {
        faults_.fill(diagnostics::kNoDtc);
        faultCount_ = count;
    }
    const auto index = static_cast<std::size_t>(message.faultIndex);
    if (index < faultCount_) {
        faults_[index] = static_cast<diagnostics::TDtcCode>(message.faultDtc);
    }
}

EFreshness CDashboardModel::freshness(core::TTimePoint receivedAt, bool seen, core::TTimePoint now) noexcept {
    if (!seen) {
        return EFreshness::kNoData;
    }
    return now - receivedAt >= kSilentAfter ? EFreshness::kSilent : EFreshness::kOk;
}

bool CDashboardModel::dashboardStatusCurrent(core::TTimePoint now) const noexcept {
    return freshness(dashboardStatus_.latest, now) == EFreshness::kOk;
}

bool CDashboardModel::amberLamp(core::TTimePoint now) const noexcept {
    return dashboardStatusCurrent(now) && dashboardStatus_.latest.message.amberLamp;
}

bool CDashboardModel::redLamp(core::TTimePoint now) const noexcept {
    return dashboardStatusCurrent(now) && dashboardStatus_.latest.message.redLamp;
}

bool CDashboardModel::alert(core::TTimePoint now) const noexcept {
    return dashboardStatusCurrent(now) && dashboardStatus_.latest.message.alert;
}

std::size_t CDashboardModel::faultCount(core::TTimePoint now) const noexcept {
    return dashboardStatusCurrent(now) ? faultCount_ : 0U;
}

diagnostics::TDtcCode CDashboardModel::fault(std::size_t index) const noexcept {
    return index < faultCount_ ? faults_[index] : diagnostics::kNoDtc;
}

const SLatest<comm::SEngineStatus>& CDashboardModel::engineStatus() const noexcept {
    return engineStatus_.latest;
}

const SLatest<comm::SBrakeStatus>& CDashboardModel::brakeStatus() const noexcept {
    return brakeStatus_.latest;
}

const SLatest<comm::SLightCommand>& CDashboardModel::lightCommand() const noexcept {
    return lightCommand_.latest;
}

const SLatest<comm::SLightStatus>& CDashboardModel::lightStatus() const noexcept {
    return lightStatus_.latest;
}

const SLatest<comm::SVehicleState>& CDashboardModel::vehicleState() const noexcept {
    return vehicleState_.latest;
}

const SLatest<comm::SDashboardStatus>& CDashboardModel::dashboardStatus() const noexcept {
    return dashboardStatus_.latest;
}

const SLatest<comm::SBatteryStatus>& CDashboardModel::batteryStatus() const noexcept {
    return batteryStatus_.latest;
}

}  // namespace cvc::dashboard
