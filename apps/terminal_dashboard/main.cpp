// Terminal dashboard: listens to the CAN bus and shows the warning lamps, the messages and the active
// faults, redrawn every 50 ms; rings the terminal bell when the alert starts. It only receives; it never sends.

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/socket_can_bus.hpp"
#include "common/version_option.hpp"
#include "core/system_clock.hpp"
#include "dashboard/dashboard_model.hpp"
#include "dashboard/terminal_view.hpp"
#include "dashboard/text_buffer.hpp"

namespace {

using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::comm::EReceiveResult;
using cvc::comm::SReceivedFrame;
using cvc::core::CSystemClock;
using cvc::core::TTimePoint;
using cvc::dashboard::CDashboardModel;
using cvc::dashboard::CTextBuffer;

constexpr std::string_view kDefaultInterface = "vcan0";
// With the 20 ms of the bus, a lamp shows within 70 ms of its fault being confirmed (SYS_DISP_002).
constexpr auto kRefreshPeriod = std::chrono::milliseconds(50);

volatile std::sig_atomic_t gStop = 0;

extern "C" void onStopSignal(int /*signal*/) {
    gStop = 1;
}

// Large objects with static storage, so they do not depend on the stack size.
CDashboardModel gModel;
CTextBuffer gText;

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("terminal_dashboard", argc, argv)) {
        return EXIT_SUCCESS;
    }

    const std::string_view interfaceName = argc > 1 ? std::string_view(argv[1]) : kDefaultInterface;

    CSystemClock clock;
    CSocketCanBus bus(clock);
    if (bus.open(interfaceName, EBusMode::kSimulation) != EOpenResult::kOpened) {
        std::fprintf(stderr, "cannot open CAN interface %.*s\n", static_cast<int>(interfaceName.size()),
                     interfaceName.data());
        return EXIT_FAILURE;
    }
    std::signal(SIGINT, onStopSignal);
    std::signal(SIGTERM, onStopSignal);

    SReceivedFrame received{};
    TTimePoint nextRefresh = clock.now();
    bool alertShown = false;
    int exitCode = EXIT_SUCCESS;

    while (gStop == 0) {
        const TTimePoint now = clock.now();
        if (now >= nextRefresh) {
            const bool alert = gModel.alert(now);
            renderTerminal(gModel, now, gText);
            std::printf("\033[H\033[2J%sCentral vehicle computer - terminal dashboard on %.*s (Ctrl+C quits)\n\n%s",
                        alert && !alertShown ? "\a" : "", static_cast<int>(interfaceName.size()), interfaceName.data(),
                        gText.data());
            std::fflush(stdout);
            alertShown = alert;
            nextRefresh = now + kRefreshPeriod;
            continue;
        }
        const EReceiveResult result = bus.receive(received, nextRefresh - now);
        if (result == EReceiveResult::kReceived) {
            gModel.onFrame(received);
        } else if (result != EReceiveResult::kTimeout) {
            std::fprintf(stderr, "\nCAN interface lost\n");
            exitCode = EXIT_FAILURE;
            break;
        }
    }

    bus.close();
    return exitCode;
}
