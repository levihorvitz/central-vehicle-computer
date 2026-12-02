// Web dashboard: listens to the CAN bus and serves the dashboard to a web browser, for example the phone
// in the car mount (SYS_DISP_005): the page at http://<address>:8080/ and its event stream, updated every
// 50 ms (ADR 0015). It only receives from the bus; it never sends.

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/socket_can_bus.hpp"
#include "common/version_option.hpp"
#include "core/system_clock.hpp"
#include "dashboard/dashboard_model.hpp"
#include "dashboard/event_stream_server.hpp"
#include "dashboard/text_buffer.hpp"
#include "dashboard/web_page.hpp"
#include "dashboard/web_view.hpp"

namespace {

using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::comm::EReceiveResult;
using cvc::comm::SReceivedFrame;
using cvc::core::CSystemClock;
using cvc::core::TDuration;
using cvc::core::TTimePoint;
using cvc::dashboard::CDashboardModel;
using cvc::dashboard::CEventStreamServer;
using cvc::dashboard::CTextBuffer;

constexpr std::string_view kDefaultInterface = "vcan0";
constexpr std::uint16_t kDefaultPort = 8080U;
// 20 updates per second: smooth values (SYS_DISP_001), and a lamp within 70 ms plus the network (SYS_DISP_002).
constexpr auto kPublishPeriod = std::chrono::milliseconds(50);
// The longest wait for a frame, so the server answers a new browser quickly.
constexpr auto kMaxWait = std::chrono::milliseconds(5);

volatile std::sig_atomic_t gStop = 0;

extern "C" void onStopSignal(int /*signal*/) {
    gStop = 1;
}

// Large objects with static storage, so they do not depend on the stack size.
CDashboardModel gModel;
CTextBuffer gJson;

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("web_dashboard", argc, argv)) {
        return EXIT_SUCCESS;
    }

    const std::string_view interfaceName = argc > 1 ? std::string_view(argv[1]) : kDefaultInterface;
    const long port = argc > 2 ? std::strtol(argv[2], nullptr, 10) : kDefaultPort;
    if (port < 0 || port > UINT16_MAX) {
        std::fprintf(stderr, "usage: web_dashboard [interface] [port]\n");
        return EXIT_FAILURE;
    }

    CSystemClock clock;
    CSocketCanBus bus(clock);
    if (bus.open(interfaceName, EBusMode::kSimulation) != EOpenResult::kOpened) {
        std::fprintf(stderr, "cannot open CAN interface %.*s\n", static_cast<int>(interfaceName.size()),
                     interfaceName.data());
        return EXIT_FAILURE;
    }
    CEventStreamServer server(cvc::dashboard::webPage());
    if (!server.start(static_cast<std::uint16_t>(port))) {
        std::fprintf(stderr, "cannot listen on port %ld\n", port);
        bus.close();
        return EXIT_FAILURE;
    }
    std::signal(SIGINT, onStopSignal);
    std::signal(SIGTERM, onStopSignal);
    std::printf("Web dashboard on %.*s: open http://<this computer's address>:%u/ (Ctrl+C quits)\n",
                static_cast<int>(interfaceName.size()), interfaceName.data(), static_cast<unsigned int>(server.port()));
    std::fflush(stdout);

    SReceivedFrame received{};
    TTimePoint nextPublish = clock.now();
    int exitCode = EXIT_SUCCESS;

    while (gStop == 0) {
        server.poll();
        const TTimePoint now = clock.now();
        if (now >= nextPublish) {
            renderJson(gModel, now, gJson);
            server.publish(std::string_view(gJson.data(), gJson.size()));
            nextPublish = now + kPublishPeriod;
            continue;
        }
        const TDuration wait = std::min<TDuration>(nextPublish - now, kMaxWait);
        const EReceiveResult result = bus.receive(received, wait);
        if (result == EReceiveResult::kReceived) {
            gModel.onFrame(received);
        } else if (result != EReceiveResult::kTimeout) {
            std::fprintf(stderr, "CAN interface lost\n");
            exitCode = EXIT_FAILURE;
            break;
        }
    }

    server.stop();
    bus.close();
    return exitCode;
}
