// Terminal dashboard: listens to the CAN bus and shows the messages of the brake lights chain,
// refreshed 10 times per second. It only receives; it never sends.

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/socket_can_bus.hpp"
#include "core/system_clock.hpp"
#include "dashboard/terminal_dashboard.hpp"

namespace {

using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::comm::EReceiveResult;
using cvc::comm::SReceivedFrame;
using cvc::core::CSystemClock;
using cvc::core::TTimePoint;
using cvc::dashboard::CTerminalDashboard;

constexpr std::string_view kDefaultInterface = "vcan0";
constexpr auto kRefreshPeriod = std::chrono::milliseconds(100);

volatile std::sig_atomic_t gStop = 0;

extern "C" void onStopSignal(int /*signal*/) {
    gStop = 1;
}

}  // namespace

int main(int argc, char** argv) {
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

    CTerminalDashboard dashboard;
    CTerminalDashboard::TText text{};
    SReceivedFrame received{};
    TTimePoint nextRefresh = clock.now();
    int exitCode = EXIT_SUCCESS;

    while (gStop == 0) {
        const TTimePoint now = clock.now();
        if (now >= nextRefresh) {
            static_cast<void>(dashboard.render(now, text));
            std::printf("\033[H\033[2JCentral vehicle computer - terminal dashboard on %.*s (Ctrl+C quits)\n\n%s",
                        static_cast<int>(interfaceName.size()), interfaceName.data(), text.data());
            std::fflush(stdout);
            nextRefresh = now + kRefreshPeriod;
            continue;
        }
        const EReceiveResult result = bus.receive(received, nextRefresh - now);
        if (result == EReceiveResult::kReceived) {
            dashboard.onFrame(received);
        } else if (result != EReceiveResult::kTimeout) {
            std::fprintf(stderr, "\nCAN interface lost\n");
            exitCode = EXIT_FAILURE;
            break;
        }
    }

    bus.close();
    return exitCode;
}
