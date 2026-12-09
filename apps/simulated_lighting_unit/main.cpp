// The lighting unit of the simulated car, as a separate process on the CAN bus.
// Follows LIGHT_COMMAND and reports its lights in LIGHT_STATUS; prints every change of the brake lights.

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "app/system_config.hpp"
#include "comm/can_bus.hpp"
#include "comm/socket_can_bus.hpp"
#include "common/version_option.hpp"
#include "core/scheduler.hpp"
#include "core/system_clock.hpp"
#include "core/task.hpp"
#include "simulation/simulated_lighting_unit.hpp"

namespace {

using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::core::CCyclicScheduler;
using cvc::core::CSystemClock;
using cvc::core::ITask;
using cvc::simulation::CSimulatedLightingUnit;

constexpr std::string_view kDefaultInterface = "vcan0";

CCyclicScheduler* gScheduler = nullptr;

extern "C" void onStopSignal(int /*signal*/) {
    if (gScheduler != nullptr) {
        gScheduler->requestStop();
    }
}

// Prints the brake lights whenever they change.
class CLightsPrinter final : public ITask {
public:
    explicit CLightsPrinter(const CSimulatedLightingUnit& unit) : unit_(unit) {}

    [[nodiscard]]
    bool init() noexcept override {
        return true;
    }

    void step() override {
        if (printed_ && unit_.brakeLightsOn() == lastOn_) {
            return;
        }
        lastOn_ = unit_.brakeLightsOn();
        printed_ = true;
        std::printf("\rBrake lights: %-3s ", lastOn_ ? "ON" : "off");
        std::fflush(stdout);
    }

private:
    const CSimulatedLightingUnit& unit_;
    bool lastOn_ = false;
    bool printed_ = false;
};

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("simulated_lighting_unit", argc, argv)) {
        return EXIT_SUCCESS;
    }

    const std::string_view interfaceName = argc > 1 ? std::string_view(argv[1]) : kDefaultInterface;

    CSystemClock clock;
    CSocketCanBus bus(clock);
    CSimulatedLightingUnit unit(bus);
    CCyclicScheduler scheduler(clock, cvc::app::kCyclePeriod);
    CLightsPrinter printer(unit);

    if (!unit.init() || !printer.init() || !scheduler.registerTask(unit) || !scheduler.registerTask(printer)) {
        std::fprintf(stderr, "failed to initialise or register the tasks\n");
        return EXIT_FAILURE;
    }
    if (bus.open(interfaceName, EBusMode::kSimulation) != EOpenResult::kOpened) {
        std::fprintf(stderr, "cannot open CAN interface %.*s\n", static_cast<int>(interfaceName.size()),
                     interfaceName.data());
        return EXIT_FAILURE;
    }

    gScheduler = &scheduler;
    std::signal(SIGINT, onStopSignal);
    std::signal(SIGTERM, onStopSignal);
    std::printf("Simulated lighting unit on %.*s. Ctrl+C stops.\n", static_cast<int>(interfaceName.size()),
                interfaceName.data());

    scheduler.run();
    gScheduler = nullptr;
    bus.close();
    std::printf("\nStopped. Rejected commands: %llu, failed sends: %llu\n",
                static_cast<unsigned long long>(unit.rejectedCommands()),
                static_cast<unsigned long long>(unit.failedSends()));
    return EXIT_SUCCESS;
}
