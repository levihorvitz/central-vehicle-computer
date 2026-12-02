#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

#include "comm/can_frame.hpp"
#include "comm/e2e_receiver.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "diagnostics/dtc.hpp"

namespace cvc::dashboard {

// Whether a message is current: never received, received within the last kSilentAfter, or not since.
enum class EFreshness : std::uint8_t {
    kNoData,
    kOk,
    kSilent,
};

// The latest content of one message and when it was received.
template <typename TMessage>
struct SLatest {
    TMessage message{};
    core::TTimePoint receivedAt{};
    bool seen = false;
};

// What the dashboard unit knows: the latest content of each message it shows, and the active fault list
// built from DASHBOARD_STATUS. It only listens to the bus, like the dashboard unit in the ICD. Shared by
// the terminal and the web dashboard; the views render it.
class CDashboardModel final {
public:
    // A message not received for this long is SILENT (SYS_MON_002 uses the same bound). [SW_DSP_002]
    static constexpr core::TDuration kSilentAfter = std::chrono::milliseconds(100);
    static constexpr std::size_t kMaxFaults = 32U;  // The range of FaultCount in the ICD.

    CDashboardModel() noexcept;

    CDashboardModel(const CDashboardModel&) = delete;
    CDashboardModel& operator=(const CDashboardModel&) = delete;
    CDashboardModel(CDashboardModel&&) = delete;
    CDashboardModel& operator=(CDashboardModel&&) = delete;
    ~CDashboardModel() = default;

    // Takes in one received frame. Frames of messages it does not show, with a wrong length, or that fail
    // the E2E check as corrupted or repeated are ignored.
    // [SW_DSP_001] [SW_DSP_003]
    void onFrame(const comm::SReceivedFrame& received) noexcept;

    [[nodiscard]]
    static EFreshness freshness(core::TTimePoint receivedAt, bool seen, core::TTimePoint now) noexcept;

    template <typename TMessage>
    [[nodiscard]]
    static EFreshness freshness(const SLatest<TMessage>& latest, core::TTimePoint now) noexcept {
        return freshness(latest.receivedAt, latest.seen, now);
    }

    // The lamps and the alert as last received; all off when DASHBOARD_STATUS is not current, so a
    // stopped central computer does not leave a lamp on (the view shows it as not reporting instead).
    // [SW_DSP_002]
    [[nodiscard]]
    bool amberLamp(core::TTimePoint now) const noexcept;
    [[nodiscard]]
    bool redLamp(core::TTimePoint now) const noexcept;
    [[nodiscard]]
    bool alert(core::TTimePoint now) const noexcept;

    // The active fault list: faultCount() entries; an entry not received yet since the count last changed
    // is kNoDtc. Empty when DASHBOARD_STATUS is not current.
    // [SW_DSP_003]
    [[nodiscard]]
    std::size_t faultCount(core::TTimePoint now) const noexcept;
    [[nodiscard]]
    diagnostics::TDtcCode fault(std::size_t index) const noexcept;

    [[nodiscard]]
    const SLatest<comm::SEngineStatus>& engineStatus() const noexcept;
    [[nodiscard]]
    const SLatest<comm::SBrakeStatus>& brakeStatus() const noexcept;
    [[nodiscard]]
    const SLatest<comm::SLightCommand>& lightCommand() const noexcept;
    [[nodiscard]]
    const SLatest<comm::SLightStatus>& lightStatus() const noexcept;
    [[nodiscard]]
    const SLatest<comm::SVehicleState>& vehicleState() const noexcept;
    [[nodiscard]]
    const SLatest<comm::SDashboardStatus>& dashboardStatus() const noexcept;
    [[nodiscard]]
    const SLatest<comm::SBatteryStatus>& batteryStatus() const noexcept;

private:
    template <typename TMessage>
    struct SReceived {
        SLatest<TMessage> latest{};
        comm::CE2eReceiver e2e{TMessage::kId};
    };

    template <typename TMessage>
    static bool update(SReceived<TMessage>& received, const comm::SReceivedFrame& frame) noexcept;

    void updateFaultList(const comm::SDashboardStatus& message) noexcept;

    [[nodiscard]]
    bool dashboardStatusCurrent(core::TTimePoint now) const noexcept;

    SReceived<comm::SEngineStatus> engineStatus_;
    SReceived<comm::SBrakeStatus> brakeStatus_;
    SReceived<comm::SLightCommand> lightCommand_;
    SReceived<comm::SLightStatus> lightStatus_;
    SReceived<comm::SVehicleState> vehicleState_;
    SReceived<comm::SDashboardStatus> dashboardStatus_;
    SReceived<comm::SBatteryStatus> batteryStatus_;
    std::array<diagnostics::TDtcCode, kMaxFaults> faults_{};
    std::size_t faultCount_ = 0U;
};

}  // namespace cvc::dashboard
