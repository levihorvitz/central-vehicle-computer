#pragma once

#include <array>
#include <chrono>
#include <cstddef>

#include "comm/can_frame.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"

namespace cvc::dashboard {

// Keeps the latest content of the messages it shows and renders them as text. It only listens to
// the bus, like the dashboard unit in the ICD; terminal output is left to the caller.
class CTerminalDashboard final {
public:
    // A message not seen for this long is shown as SILENT (SYS_MON_002 uses the same bound).
    static constexpr core::TDuration kSilentAfter = std::chrono::milliseconds(100);
    static constexpr std::size_t kTextCapacity = 1024U;

    using TText = std::array<char, kTextCapacity>;

    CTerminalDashboard() = default;

    CTerminalDashboard(const CTerminalDashboard&) = delete;
    CTerminalDashboard& operator=(const CTerminalDashboard&) = delete;
    CTerminalDashboard(CTerminalDashboard&&) = delete;
    CTerminalDashboard& operator=(CTerminalDashboard&&) = delete;
    ~CTerminalDashboard() = default;

    // Takes in one received frame; frames of messages it does not show are ignored.
    void onFrame(const comm::SReceivedFrame& received) noexcept;

    // Writes the view at time now into text, null-terminated; returns the number of characters.
    std::size_t render(core::TTimePoint now, TText& text) const noexcept;

private:
    template <typename TMessage>
    struct SLatest {
        TMessage message{};
        core::TTimePoint receivedAt{};
        bool seen = false;
    };

    template <typename TMessage>
    static void update(SLatest<TMessage>& latest, const comm::SReceivedFrame& received) noexcept;

    template <typename TMessage>
    [[nodiscard]]
    static const char* state(const SLatest<TMessage>& latest, core::TTimePoint now) noexcept;

    SLatest<comm::SEngineStatus> engineStatus_;
    SLatest<comm::SBrakeStatus> brakeStatus_;
    SLatest<comm::SLightCommand> lightCommand_;
    SLatest<comm::SLightStatus> lightStatus_;
    SLatest<comm::SVehicleState> vehicleState_;
};

}  // namespace cvc::dashboard
