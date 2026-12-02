// The central vehicle computer: wires the components together and runs the cycle until SIGINT or SIGTERM.
// Start-up and shutdown order: docs/design/main.md.

#include <array>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "app/dtc_assignments.hpp"
#include "app/system_config.hpp"
#include "comm/can_bus.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/can_rx_thread.hpp"
#include "comm/interface_status.hpp"
#include "comm/socket_can_bus.hpp"
#include "common/version_option.hpp"
#include "core/scheduler.hpp"
#include "core/system_clock.hpp"
#include "diagnostics/diagnostic_server.hpp"
#include "diagnostics/dtc_file.hpp"
#include "diagnostics/dtc_recorder.hpp"
#include "diagnostics/dtc_store.hpp"
#include "diagnostics/dtc_writer.hpp"
#include "diagnostics/initiated_bit_runner.hpp"
#include "diagnostics/system_wall_clock.hpp"
#include "diagnostics/unit_dtcs.hpp"
#include "faults/fault_clearable.hpp"
#include "faults/fault_severity.hpp"
#include "managers/air_conditioning_manager.hpp"
#include "managers/battery_manager.hpp"
#include "managers/brakes_manager.hpp"
#include "managers/dashboard_manager.hpp"
#include "managers/doors_manager.hpp"
#include "managers/engine_manager.hpp"
#include "managers/health_monitor.hpp"
#include "managers/lighting_manager.hpp"
#include "managers/system_health_counters.hpp"
#include "managers/vehicle_state_manager.hpp"
#include "shared_buffer/battery_unit_status.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/door_unit_status.hpp"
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
using cvc::diagnostics::CDiagnosticServer;
using cvc::diagnostics::CDtcFile;
using cvc::diagnostics::CDtcRecorder;
using cvc::diagnostics::CDtcStore;
using cvc::diagnostics::CDtcWriter;
using cvc::diagnostics::CInitiatedBitRunner;
using cvc::diagnostics::CSystemWallClock;
using cvc::diagnostics::ELoadResult;
using cvc::diagnostics::SDtcSnapshot;
using cvc::diagnostics::SUnitDtcs;
using cvc::managers::CAirConditioningManager;
using cvc::managers::CBatteryManager;
using cvc::managers::CBrakesManager;
using cvc::managers::CDashboardManager;
using cvc::managers::CDoorsManager;
using cvc::managers::CEngineManager;
using cvc::managers::CHealthMonitor;
using cvc::managers::CLightingManager;
using cvc::managers::CSystemHealthCounters;
using cvc::managers::CVehicleStateManager;
using cvc::shared_buffer::CStatusEntry;
using cvc::shared_buffer::EVehicleState;
using cvc::shared_buffer::SBatteryUnitStatus;
using cvc::shared_buffer::SBrakeUnitStatus;
using cvc::shared_buffer::SDoorUnitStatus;
using cvc::shared_buffer::SEngineUnitStatus;
using cvc::shared_buffer::SUnitFaults;

constexpr std::string_view kDefaultInterface = "vcan0";
constexpr const char* kDefaultDtcFile = "cvc_dtcs.txt";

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
    std::printf("%s: power-on BIT %s; faults: highest %s, silence %s, self-test %s, fault bits 0x%02x\n", unit,
                faults.powerOnBitPassed ? "passed" : "not passed", severityText(faults),
                faults.silenceFaultActive ? "active" : "inactive", faults.selfTestFaultActive ? "active" : "inactive",
                static_cast<unsigned int>(faults.activeFaults));
}

SUnitDtcs healthDtcs() {
    SUnitDtcs dtcs;
    dtcs.faults[CHealthMonitor::kInterfaceLost] = cvc::app::dtc::kCanBusLost;
    dtcs.faults[CHealthMonitor::kOverruns] = cvc::app::dtc::kRepeatedOverruns;
    dtcs.faults[CHealthMonitor::kReceiveLosses] = cvc::app::dtc::kReceivedFramesLost;
    return dtcs;
}

SUnitDtcs engineDtcs() {
    SUnitDtcs dtcs;
    dtcs.silence = cvc::app::dtc::kEngineSilent;
    dtcs.selfTest = cvc::app::dtc::kEngineSelfTestFailed;
    dtcs.faults[CEngineManager::kEngineFaultReported] = cvc::app::dtc::kEngineFaultReported;
    dtcs.faults[CEngineManager::kCoolantTempHigh] = cvc::app::dtc::kCoolantTempHigh;
    dtcs.faults[CEngineManager::kImplausibleSpeed] = cvc::app::dtc::kImplausibleEngineSpeed;
    return dtcs;
}

SUnitDtcs brakesDtcs() {
    SUnitDtcs dtcs;
    dtcs.silence = cvc::app::dtc::kBrakesSilent;
    dtcs.selfTest = cvc::app::dtc::kBrakesSelfTestFailed;
    dtcs.faults[CBrakesManager::kAbsFault] = cvc::app::dtc::kAbsFault;
    dtcs.faults[CBrakesManager::kImplausiblePressure] = cvc::app::dtc::kImplausibleBrakePressure;
    return dtcs;
}

SUnitDtcs lightingDtcs() {
    SUnitDtcs dtcs;
    dtcs.silence = cvc::app::dtc::kLightingSilent;
    dtcs.selfTest = cvc::app::dtc::kLightingSelfTestFailed;
    dtcs.faults[CLightingManager::kBrakeLightBulbFault] = cvc::app::dtc::kBrakeLightBulbFault;
    dtcs.faults[CLightingManager::kCommandNotFollowed] = cvc::app::dtc::kBrakeLightsNotFollowing;
    return dtcs;
}

SUnitDtcs batteryDtcs() {
    SUnitDtcs dtcs;
    dtcs.silence = cvc::app::dtc::kBatterySilent;
    dtcs.selfTest = cvc::app::dtc::kBatterySelfTestFailed;
    dtcs.faults[CBatteryManager::kVoltageLow] = cvc::app::dtc::kBatteryVoltageLow;
    dtcs.faults[CBatteryManager::kVoltageHigh] = cvc::app::dtc::kBatteryVoltageHigh;
    return dtcs;
}

SUnitDtcs doorsDtcs() {
    SUnitDtcs dtcs;
    dtcs.silence = cvc::app::dtc::kDoorsSilent;
    dtcs.selfTest = cvc::app::dtc::kDoorsSelfTestFailed;
    dtcs.faults[CDoorsManager::kDoorOpenWhileMoving] = cvc::app::dtc::kDoorOpenWhileMoving;
    return dtcs;
}

SUnitDtcs airConditioningDtcs() {
    SUnitDtcs dtcs;
    dtcs.silence = cvc::app::dtc::kAirConditioningSilent;
    dtcs.selfTest = cvc::app::dtc::kAirConditioningSelfTestFailed;
    dtcs.faults[CAirConditioningManager::kCompressorNotAllowed] = cvc::app::dtc::kCompressorNotAllowed;
    return dtcs;
}

// One source of faults: the health monitor or a vehicle unit's manager.
struct SFaultSource {
    const char* name = "";
    CStatusEntry<SUnitFaults>* faults = nullptr;
    SUnitDtcs dtcs{};
    cvc::faults::IFaultClearable* clearable = nullptr;
    cvc::comm::EBitTarget bitTarget = cvc::comm::EBitTarget::kNone;  // kNone: no initiated self-test.
};

// Large objects with static storage, so they do not depend on the stack size.
TCanRxQueue gRxQueue;

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("central_vehicle_computer", argc, argv)) {
        return EXIT_SUCCESS;
    }

    const std::string_view interfaceName = argc > 1 ? std::string_view(argv[1]) : kDefaultInterface;
    const char* const dtcFilePath = argc > 2 ? argv[2] : kDefaultDtcFile;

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
    CStatusEntry<SBatteryUnitStatus> batteryUnit;
    CStatusEntry<SUnitFaults> batteryFaults;
    CBatteryManager battery(clock, dispatcher, batteryUnit, batteryFaults);
    CStatusEntry<SDoorUnitStatus> doorUnit;
    CStatusEntry<SUnitFaults> doorFaults;
    CDoorsManager doors(clock, dispatcher, brakeUnit, doorUnit, doorFaults);
    CStatusEntry<SUnitFaults> lightingFaults;
    CLightingManager lighting(clock, dispatcher, brakeUnit, bus, interfaceStatus, lightingFaults);
    CStatusEntry<EVehicleState> vehicleState;
    CVehicleStateManager vehicle(clock, vehicleState, bus, interfaceStatus);
    CStatusEntry<SUnitFaults> airConditioningFaults;
    CAirConditioningManager airConditioning(clock, dispatcher, vehicleState, engineUnit, batteryUnit, bus,
                                            interfaceStatus, airConditioningFaults);
    CDashboardManager dashboard(bus, interfaceStatus);
    CInitiatedBitRunner initiatedBit(clock, bus, interfaceStatus);
    CCyclicScheduler scheduler(clock, cvc::app::kCyclePeriod);
    const CSystemHealthCounters healthCounters(scheduler, bus, rxThread, interfaceStatus);
    CStatusEntry<SUnitFaults> healthFaults;
    CHealthMonitor health(clock, healthCounters, healthFaults);
    const CSystemWallClock wallClock;
    CDtcStore dtcStore;
    const CDtcFile dtcFile(dtcFilePath);
    CDtcWriter dtcWriter(dtcFile);
    CDtcRecorder dtcRecorder(wallClock, dtcStore, dtcWriter);
    CDiagnosticServer diagnostics(clock, dispatcher, bus, interfaceStatus, dtcStore);

    // 2. Load the stored DTCs (SW_DIAG_004); a missing or damaged file means none are stored (SW_DIAG_005).
    SDtcSnapshot loaded;
    switch (dtcFile.load(loaded)) {
        case ELoadResult::kLoaded:
            dtcStore.restore(loaded);
            std::printf("Loaded %zu stored DTCs from %s\n", loaded.count, dtcFilePath);
            break;
        case ELoadResult::kNoFile:
            break;
        case ELoadResult::kCorrupted:
            std::fprintf(stderr, "warning: %s is damaged; starting without stored DTCs\n", dtcFilePath);
            break;
    }

    const std::array<SFaultSource, 7U> sources{{
        {"Central computer", &healthFaults, healthDtcs(), &health, cvc::comm::EBitTarget::kNone},
        {"Engine", &engineFaults, engineDtcs(), &engine, cvc::comm::EBitTarget::kEngine},
        {"Brakes", &brakeFaults, brakesDtcs(), &brakes, cvc::comm::EBitTarget::kBrakes},
        {"Battery", &batteryFaults, batteryDtcs(), &battery, cvc::comm::EBitTarget::kBattery},
        {"Doors", &doorFaults, doorsDtcs(), &doors, cvc::comm::EBitTarget::kDoors},
        {"Lighting", &lightingFaults, lightingDtcs(), &lighting, cvc::comm::EBitTarget::kLighting},
        {"Air conditioning", &airConditioningFaults, airConditioningDtcs(), &airConditioning,
         cvc::comm::EBitTarget::kAirConditioning},
    }};
    for (const SFaultSource& source : sources) {
        if (!diagnostics.addClearable(*source.clearable) || !vehicle.addUnit(*source.faults) ||
            !dashboard.addUnit(*source.faults, source.dtcs) || !dtcRecorder.addUnit(*source.faults, source.dtcs) ||
            (source.bitTarget != cvc::comm::EBitTarget::kNone &&
             !initiatedBit.addUnit(source.bitTarget, *source.faults))) {
            std::fprintf(stderr, "failed to add the faults of %s\n", source.name);
            return EXIT_FAILURE;
        }
    }

    //    Initialise every task in execution order; each registers its identifiers with the dispatcher.
    if (!diagnostics.setInitiatedBit(initiatedBit) || !diagnostics.init() || !health.init() || !engine.init() ||
        !brakes.init() || !battery.init() || !doors.init() || !vehicle.init() || !lighting.init() ||
        !airConditioning.init() || !dashboard.init() || !initiatedBit.init()) {
        std::fprintf(stderr, "a task failed to initialise\n");
        return EXIT_FAILURE;
    }

    // 3. The dispatcher runs first in every cycle (SW_CANRX_014), then the diagnostic server, so a clear takes
    //    effect in the same cycle; then the health monitor and the reporting managers (the doors after the
    //    brakes, for the speed), the vehicle state manager, the reacting managers (ADR 0002), and last the
    //    tasks that read every fault of the cycle: dashboard, initiated self-test and DTC recorder.
    if (!scheduler.registerTask(dispatcher) || !scheduler.registerTask(diagnostics) ||
        !scheduler.registerTask(health) || !scheduler.registerTask(engine) || !scheduler.registerTask(brakes) ||
        !scheduler.registerTask(battery) || !scheduler.registerTask(doors) || !scheduler.registerTask(vehicle) ||
        !scheduler.registerTask(lighting) || !scheduler.registerTask(airConditioning) ||
        !scheduler.registerTask(dashboard) || !scheduler.registerTask(initiatedBit) ||
        !scheduler.registerTask(dtcRecorder)) {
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
    if (!dtcWriter.start()) {
        std::fprintf(stderr, "cannot start the DTC writer thread\n");
        rxThread.stop();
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
    // The writer writes what it was last offered; the final content is written once more, outside any cycle.
    dtcWriter.stop();
    const bool dtcsSaved = dtcFile.save(dtcStore.snapshot());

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
    std::printf("Battery unit: %llu corrupted, %llu repeated, %llu lost%s\n", toUll(battery.corruptedMessages()),
                toUll(battery.repeatedMessages()), toUll(battery.lostMessages()),
                battery.isUnitSilent() ? ", silent" : "");
    std::printf("Door unit: %llu corrupted, %llu repeated, %llu lost%s\n", toUll(doors.corruptedMessages()),
                toUll(doors.repeatedMessages()), toUll(doors.lostMessages()), doors.isUnitSilent() ? ", silent" : "");
    std::printf("Lighting unit: %llu corrupted, %llu repeated, %llu lost%s; %llu failed command sends\n",
                toUll(lighting.corruptedMessages()), toUll(lighting.repeatedMessages()), toUll(lighting.lostMessages()),
                lighting.isUnitSilent() ? ", silent" : "", toUll(lighting.failedSends()));
    std::printf("Air conditioning unit: %llu corrupted, %llu repeated, %llu lost%s; %llu failed command sends\n",
                toUll(airConditioning.corruptedMessages()), toUll(airConditioning.repeatedMessages()),
                toUll(airConditioning.lostMessages()), airConditioning.isUnitSilent() ? ", silent" : "",
                toUll(airConditioning.failedSends()));
    std::printf("Vehicle state: %s; %llu failed VEHICLE_STATE sends\n", vehicleStateText(vehicleState.value()),
                toUll(vehicle.failedSends()));
    std::printf("Dashboard: %llu failed DASHBOARD_STATUS sends; self-test: %llu failed BIT_REQUEST sends\n",
                toUll(dashboard.failedSends()), toUll(initiatedBit.failedSends()));
    for (const SFaultSource& source : sources) {
        printFaults(source.name, source.faults->value());
    }
    std::printf("Stored DTCs: %zu (%llu not stored, store full); file %s %s, %llu failed writes\n",
                dtcStore.snapshot().count, toUll(dtcStore.notStored()), dtcFilePath, dtcsSaved ? "saved" : "NOT saved",
                toUll(dtcWriter.failedWrites()));
    std::printf("CAN interface: %s\n", interfaceStatus.get() == EInterfaceStatus::kLost ? "lost" : "available");
    return EXIT_SUCCESS;
}
