// The central vehicle computer program: brings up the system (app::CCentralVehicleComputer) on a CAN
// interface and runs it until SIGINT or SIGTERM.

#include <csignal>
#include <cstdlib>
#include <string_view>

#include "app/central_vehicle_computer.hpp"
#include "comm/socket_can_bus.hpp"
#include "common/version_option.hpp"
#include "core/system_clock.hpp"

namespace {

constexpr std::string_view kDefaultInterface = "vcan0";
constexpr const char* kDefaultDtcFile = "cvc_dtcs.txt";
constexpr const char* kDefaultFaultConfiguration = "config/faults.cfg";  // From the repository's root.

cvc::app::CCentralVehicleComputer* gComputer = nullptr;

extern "C" void onStopSignal(int /*signal*/) {
    if (gComputer != nullptr) {
        gComputer->requestStop();  // Only stores an atomic flag.
    }
}

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("central_vehicle_computer", argc, argv)) {
        return EXIT_SUCCESS;
    }

    const std::string_view interfaceName = argc > 1 ? std::string_view(argv[1]) : kDefaultInterface;
    const char* const dtcFilePath = argc > 2 ? argv[2] : kDefaultDtcFile;
    const char* const faultConfigurationPath = argc > 3 ? argv[3] : kDefaultFaultConfiguration;

    // Static storage, so the system (with its receive queue and DTC store) does not depend on the stack size.
    // Built in this order, so they are destroyed in the reverse order: the system before the bus and the clock.
    static cvc::core::CSystemClock clock;
    static cvc::comm::CSocketCanBus bus(clock);
    static cvc::app::CCentralVehicleComputer computer(clock, bus, interfaceName, dtcFilePath, faultConfigurationPath);

    gComputer = &computer;
    std::signal(SIGINT, onStopSignal);
    std::signal(SIGTERM, onStopSignal);
    const bool ran = computer.run();
    gComputer = nullptr;
    return ran ? EXIT_SUCCESS : EXIT_FAILURE;
}
