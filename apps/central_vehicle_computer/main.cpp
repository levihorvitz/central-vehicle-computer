// The central vehicle computer: wires the components together and runs the cycle until SIGINT or SIGTERM.
// Start-up and shutdown order: docs/design/main.md.

#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "app/system_config.hpp"
#include "comm/can_bus.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/can_rx_thread.hpp"
#include "comm/interface_status.hpp"
#include "comm/socket_can_bus.hpp"
#include "core/scheduler.hpp"
#include "core/system_clock.hpp"
#include "faults/fault_severity.hpp"
#include "managers/brakes_manager.hpp"
#include "managers/engine_manager.hpp"
#include "managers/health_monitor.hpp"
#include "managers/lighting_manager.hpp"
#include "managers/system_health_counters.hpp"
#include "managers/vehicle_state_manager.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/engine_unit_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "shared_buffer/vehicle_state.hpp"

namespace {

using cvc::comm::CCanRxDispatcher;
using cvc::comm::CCanRxThread;
using cvc::comm::CInterfaceStatus;
using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EInterfaceStatus;
using cvc::comm::EOpenResult;
using cvc::comm::TCanRxQueue;
using cvc::core::CCyclicScheduler;
using cvc::core::CSystemClock;
using cvc::managers::CBrakesManager;
using cvc::managers::CEngineManager;
using cvc::managers::CHealthMonitor;
using cvc::managers::CLightingManager;
using cvc::managers::CSystemHealthCounters;
using cvc::managers::CVehicleStateManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::EVehicleState;
using cvc::shared_buffer::SBrakeUnitStatus;
using cvc::shared_buffer::SEngineUnitStatus;
using cvc::shared_buffer::SUnitFaults;

constexpr std::string_view kDefaultInterface = "vcan0";

CCyclicScheduler* gScheduler = nullptr;

extern "C" void onStopSignal(int /*signal*/) {
    if (gScheduler != nullptr) {
        gScheduler->requestStop();  // Only stores an atomic flag.
    }
}

unsigned long long toUll(std::uint64_t value) {
    return static_cast<unsigned long long>(value);
}

double toMilliseconds(cvc::core::TDuration duration) {
    return std::chrono::duration<double, std::milli>(duration).count();
}

const char* severityText(const SUnitFaults& faults) {
    if (!faults.highestSeverity.has_value()) {
        return "none";
    }
    switch (*faults.highestSeverity) {
        case cvc::faults::EFaultSeverity::kInfo:
            return "Info";
        case cvc::faults::EFaultSeverity::kWarning:
            return "Warning";
        case cvc::faults::EFaultSeverity::kDegraded:
            return "Degraded";
        case cvc::faults::EFaultSeverity::kCritical:
            return "Critical";
    }
    return "?";
}

const char* vehicleStateText(EVehicleState state) {
    switch (state) {
        case EVehicleState::kStarting:
            return "Starting";
        case EVehicleState::kNormal:
            return "Normal";
        case EVehicleState::kLimited:
            return "Limited";
        case EVehicleState::kSafe:
            return "Safe";
    }
    return "?";
}

void printFaults(const char* unit, const SUnitFaults& faults) {
    std::printf("%s: power-on BIT %s; faults: highest %s, silence %s, power-on BIT %s, fault bits 0x%02x\n", unit,
                faults.powerOnBitPassed ? "passed" : "not passed", severityText(faults),
                faults.silenceFaultActive ? "active" : "inactive", faults.powerOnBitFaultActive ? "active" : "inactive",
                static_cast<unsigned int>(faults.activeFaults));
}

// Large objects with static storage, so they do not depend on the stack size.
TCanRxQueue gRxQueue;

}  // namespace

int main(int argc, char** argv) {
    const std::string_view interfaceName = argc > 1 ? std::string_view(argv[1]) : kDefaultInterface;

    // 1. Construct: constructors only store their dependencies (ADR 0009).
    CSystemClock clock;
    CSocketCanBus bus(clock);
    CInterfaceStatus interfaceStatus;
    CCanRxThread rxThread(bus, gRxQueue, interfaceStatus);
    CCanRxDispatcher dispatcher(gRxQueue);
    CStatusEntry<SEngineUnitStatus> engineUnit;
    CStatusEntry<SUnitFaults> engineFaults;
    CEngineManager engine(clock, dispatcher, engineUnit, engineFaults);
    CStatusEntry<SBrakeUnitStatus> brakeUnit;
    CStatusEntry<SUnitFaults> brakeFaults;
    CBrakesManager brakes(clock, dispatcher, brakeUnit, brakeFaults);
    CStatusEntry<SUnitFaults> lightingFaults;
    CLightingManager lighting(clock, dispatcher, brakeUnit, bus, interfaceStatus, lightingFaults);
    CStatusEntry<EVehicleState> vehicleState;
    CVehicleStateManager vehicle(clock, vehicleState, bus, interfaceStatus);
    CCyclicScheduler scheduler(clock, cvc::app::kCyclePeriod);
    const CSystemHealthCounters healthCounters(scheduler, bus, rxThread, interfaceStatus);
    CStatusEntry<SUnitFaults> healthFaults;
    CHealthMonitor health(clock, healthCounters, healthFaults);

    // 2. Initialise every manager in execution order; each registers its identifier with the dispatcher.
    if (!health.init()) {
        std::fprintf(stderr, "health monitor failed to initialise\n");
        return EXIT_FAILURE;
    }
    if (!engine.init()) {
        std::fprintf(stderr, "engine manager failed to initialise\n");
        return EXIT_FAILURE;
    }
    if (!brakes.init()) {
        std::fprintf(stderr, "brakes manager failed to initialise\n");
        return EXIT_FAILURE;
    }
    if (!vehicle.addUnit(healthFaults) || !vehicle.addUnit(engineFaults) || !vehicle.addUnit(brakeFaults) ||
        !vehicle.addUnit(lightingFaults) || !vehicle.init()) {
        std::fprintf(stderr, "vehicle state manager failed to initialise\n");
        return EXIT_FAILURE;
    }
    if (!lighting.init()) {
        std::fprintf(stderr, "lighting manager failed to initialise\n");
        return EXIT_FAILURE;
    }

    // 3. The dispatcher runs first in every cycle (SW_CANRX_014); then the health monitor and the reporting
    //    managers, the vehicle state manager and the reacting managers (ADR 0002).
    if (!scheduler.registerTask(dispatcher) || !scheduler.registerTask(health) || !scheduler.registerTask(engine) ||
        !scheduler.registerTask(brakes) || !scheduler.registerTask(vehicle) || !scheduler.registerTask(lighting)) {
        std::fprintf(stderr, "failed to register the tasks\n");
        return EXIT_FAILURE;
    }

    // 4. Open the bus before the receive thread starts.
    if (bus.open(interfaceName, EBusMode::kSimulation) != EOpenResult::kOpened) {
        std::fprintf(stderr, "cannot open CAN interface %.*s\n", static_cast<int>(interfaceName.size()),
                     interfaceName.data());
        return EXIT_FAILURE;
    }
    if (!rxThread.start()) {
        std::fprintf(stderr, "cannot start the receive thread\n");
        bus.close();
        return EXIT_FAILURE;
    }

    // 5. Run until a stop signal.
    gScheduler = &scheduler;
    std::signal(SIGINT, onStopSignal);
    std::signal(SIGTERM, onStopSignal);
    std::printf("Central vehicle computer running on %.*s. Ctrl+C stops.\n", static_cast<int>(interfaceName.size()),
                interfaceName.data());
    std::fflush(stdout);
    scheduler.run();
    gScheduler = nullptr;

    // 6. Stop the receive thread before closing the bus.
    rxThread.stop();
    bus.close();

    const auto stats = scheduler.stats();
    std::printf("Stopped after %llu cycles: %llu overruns, max execution %.3f ms, max start delay %.3f ms\n",
                toUll(stats.cycles), toUll(stats.overruns), toMilliseconds(stats.maxExecutionTime),
                toMilliseconds(stats.maxStartDelay));
    std::printf("Receive: %llu discarded (queue full), %llu dropped by the bus, %llu unregistered\n",
                toUll(rxThread.discardedFrames()), toUll(bus.droppedFrames()), toUll(dispatcher.unregisteredFrames()));
    std::printf("Engine unit: %llu corrupted, %llu repeated, %llu lost%s\n", toUll(engine.corruptedMessages()),
                toUll(engine.repeatedMessages()), toUll(engine.lostMessages()),
                engine.isUnitSilent() ? ", silent" : "");
    std::printf("Brake unit: %llu corrupted, %llu repeated, %llu lost%s\n", toUll(brakes.corruptedMessages()),
                toUll(brakes.repeatedMessages()), toUll(brakes.lostMessages()),
                brakes.isUnitSilent() ? ", silent" : "");
    std::printf("Lighting unit: %llu corrupted, %llu repeated, %llu lost%s; %llu failed command sends\n",
                toUll(lighting.corruptedMessages()), toUll(lighting.repeatedMessages()), toUll(lighting.lostMessages()),
                lighting.isUnitSilent() ? ", silent" : "", toUll(lighting.failedSends()));
    std::printf("Vehicle state: %s; %llu failed VEHICLE_STATE sends\n", vehicleStateText(vehicleState.value()),
                toUll(vehicle.failedSends()));
    printFaults("Central computer", healthFaults.value());
    printFaults("Engine", engineFaults.value());
    printFaults("Brakes", brakeFaults.value());
    printFaults("Lighting", lightingFaults.value());
    std::printf("CAN interface: %s\n", interfaceStatus.get() == EInterfaceStatus::kLost ? "lost" : "available");
    return EXIT_SUCCESS;
}
