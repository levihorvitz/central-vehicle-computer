#include "app/central_vehicle_computer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>

#include "app/dtc_assignments.hpp"
#include "app/system_config.hpp"
#include "faults/fault_severity.hpp"

namespace cvc::app {

namespace {

using diagnostics::SUnitDtcs;
using managers::CAirConditioningManager;
using managers::CBatteryManager;
using managers::CBrakesManager;
using managers::CDoorsManager;
using managers::CEngineManager;
using managers::CHealthMonitor;
using managers::CLightingManager;
using shared_buffer::EVehicleState;
using shared_buffer::SUnitFaults;

unsigned long long toUll(std::uint64_t value) {
    return static_cast<unsigned long long>(value);
}

double toMilliseconds(core::TDuration duration) {
    return std::chrono::duration<double, std::milli>(duration).count();
}

const char* severityText(const SUnitFaults& faults) {
    if (!faults.highestSeverity.has_value()) {
        return "none";
    }
    switch (*faults.highestSeverity) {
        case faults::EFaultSeverity::kInfo:
            return "Info";
        case faults::EFaultSeverity::kWarning:
            return "Warning";
        case faults::EFaultSeverity::kDegraded:
            return "Degraded";
        case faults::EFaultSeverity::kCritical:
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

SUnitDtcs healthDtcs() noexcept {
    SUnitDtcs dtcs;
    dtcs.faults[CHealthMonitor::kInterfaceLost] = dtc::kCanBusLost;
    dtcs.faults[CHealthMonitor::kOverruns] = dtc::kRepeatedOverruns;
    dtcs.faults[CHealthMonitor::kReceiveLosses] = dtc::kReceivedFramesLost;
    return dtcs;
}

SUnitDtcs engineDtcs() noexcept {
    SUnitDtcs dtcs;
    dtcs.silence = dtc::kEngineSilent;
    dtcs.selfTest = dtc::kEngineSelfTestFailed;
    dtcs.faults[CEngineManager::kEngineFaultReported] = dtc::kEngineFaultReported;
    dtcs.faults[CEngineManager::kCoolantTempHigh] = dtc::kCoolantTempHigh;
    dtcs.faults[CEngineManager::kImplausibleSpeed] = dtc::kImplausibleEngineSpeed;
    return dtcs;
}

SUnitDtcs brakesDtcs() noexcept {
    SUnitDtcs dtcs;
    dtcs.silence = dtc::kBrakesSilent;
    dtcs.selfTest = dtc::kBrakesSelfTestFailed;
    dtcs.faults[CBrakesManager::kAbsFault] = dtc::kAbsFault;
    dtcs.faults[CBrakesManager::kImplausiblePressure] = dtc::kImplausibleBrakePressure;
    return dtcs;
}

SUnitDtcs lightingDtcs() noexcept {
    SUnitDtcs dtcs;
    dtcs.silence = dtc::kLightingSilent;
    dtcs.selfTest = dtc::kLightingSelfTestFailed;
    dtcs.faults[CLightingManager::kBrakeLightBulbFault] = dtc::kBrakeLightBulbFault;
    dtcs.faults[CLightingManager::kCommandNotFollowed] = dtc::kBrakeLightsNotFollowing;
    return dtcs;
}

SUnitDtcs batteryDtcs() noexcept {
    SUnitDtcs dtcs;
    dtcs.silence = dtc::kBatterySilent;
    dtcs.selfTest = dtc::kBatterySelfTestFailed;
    dtcs.faults[CBatteryManager::kVoltageLow] = dtc::kBatteryVoltageLow;
    dtcs.faults[CBatteryManager::kVoltageHigh] = dtc::kBatteryVoltageHigh;
    return dtcs;
}

SUnitDtcs doorsDtcs() noexcept {
    SUnitDtcs dtcs;
    dtcs.silence = dtc::kDoorsSilent;
    dtcs.selfTest = dtc::kDoorsSelfTestFailed;
    dtcs.faults[CDoorsManager::kDoorOpenWhileMoving] = dtc::kDoorOpenWhileMoving;
    return dtcs;
}

SUnitDtcs airConditioningDtcs() noexcept {
    SUnitDtcs dtcs;
    dtcs.silence = dtc::kAirConditioningSilent;
    dtcs.selfTest = dtc::kAirConditioningSelfTestFailed;
    dtcs.faults[CAirConditioningManager::kCompressorNotAllowed] = dtc::kCompressorNotAllowed;
    return dtcs;
}

}  // namespace

// 1. Construct: constructors only store their dependencies (ADR 0020).
CCentralVehicleComputer::CCentralVehicleComputer(core::IClock& clock, comm::ICanBus& bus,
                                                 std::string_view interfaceName, const char* dtcFilePath,
                                                 core::ILivenessListener* liveness) noexcept
    : clock_(clock),
      bus_(bus),
      interfaceName_(interfaceName),
      dtcFilePath_(dtcFilePath),
      rxThread_(bus_, rxQueue_, interfaceStatus_),
      dispatcher_(rxQueue_),
      engine_(clock_, dispatcher_, engineUnit_, engineFaults_),
      brakes_(clock_, dispatcher_, brakeUnit_, brakeFaults_),
      battery_(clock_, dispatcher_, batteryUnit_, batteryFaults_),
      doors_(clock_, dispatcher_, brakeUnit_, doorUnit_, doorFaults_),
      lighting_(clock_, dispatcher_, brakeUnit_, bus_, interfaceStatus_, lightingFaults_),
      vehicle_(clock_, vehicleState_, bus_, interfaceStatus_),
      airConditioning_(clock_, dispatcher_, vehicleState_, engineUnit_, batteryUnit_, bus_, interfaceStatus_,
                       airConditioningFaults_),
      dashboard_(bus_, interfaceStatus_),
      initiatedBit_(clock_, bus_, interfaceStatus_),
      scheduler_(clock_, kCyclePeriod, liveness),
      healthCounters_(scheduler_, bus_, rxThread_, interfaceStatus_),
      health_(clock_, healthCounters_, healthFaults_),
      dtcFile_(dtcFilePath_),
      dtcWriter_(dtcFile_),
      dtcRecorder_(wallClock_, dtcStore_, dtcWriter_),
      diagnostics_(clock_, dispatcher_, bus_, interfaceStatus_, dtcStore_),
      faultSources_{{
          {"Central computer", &healthFaults_, healthDtcs(), &health_, comm::EBitTarget::kNone},
          {"Engine", &engineFaults_, engineDtcs(), &engine_, comm::EBitTarget::kEngine},
          {"Brakes", &brakeFaults_, brakesDtcs(), &brakes_, comm::EBitTarget::kBrakes},
          {"Battery", &batteryFaults_, batteryDtcs(), &battery_, comm::EBitTarget::kBattery},
          {"Doors", &doorFaults_, doorsDtcs(), &doors_, comm::EBitTarget::kDoors},
          {"Lighting", &lightingFaults_, lightingDtcs(), &lighting_, comm::EBitTarget::kLighting},
          {"Air conditioning", &airConditioningFaults_, airConditioningDtcs(), &airConditioning_,
           comm::EBitTarget::kAirConditioning},
      }},
      // Execution order. The dispatcher runs first in every cycle (SW_CANRX_014), then the diagnostic server,
      // so a clear takes effect in the same cycle; then the health monitor and the reporting managers (the
      // doors after the brakes, for the speed), the vehicle state manager, the reacting managers (ADR 0002),
      // and last the tasks that read every fault of the cycle: dashboard, initiated self-test and DTC recorder.
      tasks_{{
          {"CAN receive dispatcher", &dispatcher_},
          {"Diagnostic server", &diagnostics_},
          {"Health monitor", &health_},
          {"Engine manager", &engine_},
          {"Brakes manager", &brakes_},
          {"Battery manager", &battery_},
          {"Doors manager", &doors_},
          {"Vehicle state manager", &vehicle_},
          {"Lighting manager", &lighting_},
          {"Air conditioning manager", &airConditioning_},
          {"Dashboard manager", &dashboard_},
          {"Initiated self-test runner", &initiatedBit_},
          {"DTC recorder", &dtcRecorder_},
      }} {}

bool CCentralVehicleComputer::run() {
    if (!startUp()) {
        return false;
    }

    // 5. Run until requestStop().
    std::printf("Central vehicle computer running on %.*s. Ctrl+C stops.\n", static_cast<int>(interfaceName_.size()),
                interfaceName_.data());
    std::fflush(stdout);
    scheduler_.run();

    const bool dtcsSaved = shutDown();
    printSummary(dtcsSaved);
    return true;
}

void CCentralVehicleComputer::requestStop() noexcept {
    scheduler_.requestStop();
}

bool CCentralVehicleComputer::startUp() {
    loadStoredDtcs();
    return addFaultSources() && initTasks() && registerTasks() && startCommunication();
}

// 2. Load the stored DTCs (SW_DIAG_004); a missing or damaged file means none are stored (SW_DIAG_005).
void CCentralVehicleComputer::loadStoredDtcs() {
    diagnostics::SDtcSnapshot loaded;
    switch (dtcFile_.load(loaded)) {
        case diagnostics::ELoadResult::kLoaded:
            dtcStore_.restore(loaded);
            std::printf("Loaded %zu stored DTCs from %s\n", loaded.count, dtcFilePath_);
            break;
        case diagnostics::ELoadResult::kNoFile:
            break;
        case diagnostics::ELoadResult::kCorrupted:
            std::fprintf(stderr, "warning: %s is damaged; starting without stored DTCs\n", dtcFilePath_);
            break;
    }
}

//    Add the fault entries to every component that reads them.
bool CCentralVehicleComputer::addFaultSources() {
    const auto* const failed =
        std::find_if_not(faultSources_.begin(), faultSources_.end(), [this](const SFaultSource& source) {
            return addFaultSource(source);
        });
    if (failed != faultSources_.end()) {
        std::fprintf(stderr, "failed to add the faults of %s\n", failed->name);
        return false;
    }
    return true;
}

bool CCentralVehicleComputer::addFaultSource(const SFaultSource& source) {
    return diagnostics_.addClearable(*source.clearable) && vehicle_.addUnit(*source.faults) &&
           dashboard_.addUnit(*source.faults, source.dtcs) && dtcRecorder_.addUnit(*source.faults, source.dtcs) &&
           (source.bitTarget == comm::EBitTarget::kNone || initiatedBit_.addUnit(source.bitTarget, *source.faults));
}

//    Connect the initiated self-test to the diagnostic server, then initialise every task in execution order
//    (ADR 0020); each manager registers its identifiers with the dispatcher.
bool CCentralVehicleComputer::initTasks() {
    if (!diagnostics_.setInitiatedBit(initiatedBit_)) {
        std::fprintf(stderr, "failed to connect the initiated self-test to the diagnostic server\n");
        return false;
    }
    const auto* const failed = std::find_if_not(tasks_.begin(), tasks_.end(), [](const STask& entry) {
        return entry.task->init();
    });
    if (failed != tasks_.end()) {
        std::fprintf(stderr, "%s: failed to initialise\n", failed->name);
        return false;
    }
    return true;
}

// 3. Register every task with the scheduler, in the same order.
bool CCentralVehicleComputer::registerTasks() {
    const auto* const failed = std::find_if_not(tasks_.begin(), tasks_.end(), [this](const STask& entry) {
        return scheduler_.registerTask(*entry.task);
    });
    if (failed != tasks_.end()) {
        std::fprintf(stderr, "%s: failed to register with the scheduler\n", failed->name);
        return false;
    }
    return true;
}

// 4. Open the bus before the receive thread starts; then the DTC writer thread.
bool CCentralVehicleComputer::startCommunication() {
    if (bus_.open(interfaceName_, comm::EBusMode::kSimulation) != comm::EOpenResult::kOpened) {
        std::fprintf(stderr, "cannot open CAN interface %.*s\n", static_cast<int>(interfaceName_.size()),
                     interfaceName_.data());
        return false;
    }
    if (!rxThread_.start()) {
        std::fprintf(stderr, "cannot start the receive thread\n");
        bus_.close();
        return false;
    }
    if (!dtcWriter_.start()) {
        std::fprintf(stderr, "cannot start the DTC writer thread\n");
        rxThread_.stop();
        bus_.close();
        return false;
    }
    return true;
}

// 6. Stop the receive thread before closing the bus. The writer writes what it was last offered; the final
//    content is written once more, outside any cycle.
bool CCentralVehicleComputer::shutDown() {
    rxThread_.stop();
    bus_.close();
    dtcWriter_.stop();
    return dtcFile_.save(dtcStore_.snapshot());
}

void CCentralVehicleComputer::printSummary(bool dtcsSaved) const {
    const auto stats = scheduler_.stats();
    std::printf("Stopped after %llu cycles: %llu overruns, max execution %.3f ms, max start delay %.3f ms\n",
                toUll(stats.cycles), toUll(stats.overruns), toMilliseconds(stats.maxExecutionTime),
                toMilliseconds(stats.maxStartDelay));
    std::printf("Receive: %llu discarded (queue full), %llu dropped by the bus, %llu unregistered\n",
                toUll(rxThread_.discardedFrames()), toUll(bus_.droppedFrames()),
                toUll(dispatcher_.unregisteredFrames()));
    std::printf("Engine unit: %llu corrupted, %llu repeated, %llu lost%s\n", toUll(engine_.corruptedMessages()),
                toUll(engine_.repeatedMessages()), toUll(engine_.lostMessages()),
                engine_.isUnitSilent() ? ", silent" : "");
    std::printf("Brake unit: %llu corrupted, %llu repeated, %llu lost%s\n", toUll(brakes_.corruptedMessages()),
                toUll(brakes_.repeatedMessages()), toUll(brakes_.lostMessages()),
                brakes_.isUnitSilent() ? ", silent" : "");
    std::printf("Battery unit: %llu corrupted, %llu repeated, %llu lost%s\n", toUll(battery_.corruptedMessages()),
                toUll(battery_.repeatedMessages()), toUll(battery_.lostMessages()),
                battery_.isUnitSilent() ? ", silent" : "");
    std::printf("Door unit: %llu corrupted, %llu repeated, %llu lost%s\n", toUll(doors_.corruptedMessages()),
                toUll(doors_.repeatedMessages()), toUll(doors_.lostMessages()),
                doors_.isUnitSilent() ? ", silent" : "");
    std::printf("Lighting unit: %llu corrupted, %llu repeated, %llu lost%s; %llu failed command sends\n",
                toUll(lighting_.corruptedMessages()), toUll(lighting_.repeatedMessages()),
                toUll(lighting_.lostMessages()), lighting_.isUnitSilent() ? ", silent" : "",
                toUll(lighting_.failedSends()));
    std::printf("Air conditioning unit: %llu corrupted, %llu repeated, %llu lost%s; %llu failed command sends\n",
                toUll(airConditioning_.corruptedMessages()), toUll(airConditioning_.repeatedMessages()),
                toUll(airConditioning_.lostMessages()), airConditioning_.isUnitSilent() ? ", silent" : "",
                toUll(airConditioning_.failedSends()));
    std::printf("Vehicle state: %s; %llu failed VEHICLE_STATE sends\n", vehicleStateText(vehicleState_.value()),
                toUll(vehicle_.failedSends()));
    std::printf("Dashboard: %llu failed DASHBOARD_STATUS sends; self-test: %llu failed BIT_REQUEST sends\n",
                toUll(dashboard_.failedSends()), toUll(initiatedBit_.failedSends()));
    for (const SFaultSource& source : faultSources_) {
        printFaults(source.name, source.faults->value());
    }
    std::printf("Stored DTCs: %zu (%llu not stored, store full); file %s %s, %llu failed writes\n",
                dtcStore_.snapshot().count, toUll(dtcStore_.notStored()), dtcFilePath_,
                dtcsSaved ? "saved" : "NOT saved", toUll(dtcWriter_.failedWrites()));
    std::printf("CAN interface: %s\n", interfaceStatus_.get() == comm::EInterfaceStatus::kLost ? "lost" : "available");
}

}  // namespace cvc::app
