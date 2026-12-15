#include "app/central_vehicle_computer.hpp"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>

#include "app/detail/unit_fault_dtcs.hpp"
#include "app/dtc_assignments.hpp"
#include "app/fault_table.hpp"
#include "app/system_config.hpp"
#include "faults/fault_severity.hpp"
#include "faults/unit_fault_severities.hpp"

namespace cvc::app {

namespace {

using shared_buffer::EVehicleState;
using shared_buffer::SUnitFaults;

// The severity of each fault of one source, by its DTC, from the fault configuration (ADR 0023).
faults::SUnitFaultSeverities severitiesOf(const diagnostics::SUnitDtcs& dtcs,
                                          const diagnostics::CFaultConfiguration& configuration) {
    const auto severityOf = [&configuration](diagnostics::TDtcCode dtc) {
        if (dtc == diagnostics::kNoDtc) {
            return faults::EFaultSeverity::kInfo;  // No such fault: never active.
        }
        if (dtc == dtc::kInvalidConfiguration) {
            return kInvalidConfigurationSeverity;
        }
        return configuration.severityOf(dtc).value_or(faults::EFaultSeverity::kCritical);
    };
    faults::SUnitFaultSeverities severities;
    severities.silence = severityOf(dtcs.silence);
    severities.selfTest = severityOf(dtcs.selfTest);
    for (std::size_t i = 0U; i < severities.faults.size(); ++i) {
        severities.faults[i] = severityOf(dtcs.faults[i]);
    }
    return severities;
}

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

}  // namespace

// 1. Construct: constructors only store their dependencies (ADR 0020).
CCentralVehicleComputer::CCentralVehicleComputer(core::IClock& clock, comm::ICanBus& bus,
                                                 std::string_view interfaceName, const char* dtcFilePath,
                                                 const char* faultConfigurationPath,
                                                 core::ILivenessListener* liveness) noexcept
    : clock_(clock),
      bus_(bus),
      interfaceName_(interfaceName),
      dtcFilePath_(dtcFilePath),
      faultConfigurationPath_(faultConfigurationPath),
      faultConfiguration_(kFaultDefinitions),
      rxThread_(bus_, rxQueue_, interfaceStatus_),
      dispatcher_(rxQueue_),
      engine_(clock_, dispatcher_, engineUnit_.writer(), engineFaults_.writer(), clearFaultsRequests_.reader()),
      brakes_(clock_, dispatcher_, brakeUnit_.writer(), brakeFaults_.writer(), clearFaultsRequests_.reader()),
      battery_(clock_, dispatcher_, batteryUnit_.writer(), batteryFaults_.writer(), clearFaultsRequests_.reader()),
      doors_(clock_, dispatcher_, brakeUnit_.reader(), doorUnit_.writer(), doorFaults_.writer(),
             clearFaultsRequests_.reader()),
      lighting_(clock_, dispatcher_, brakeUnit_.reader(), bus_, interfaceStatus_, lightingFaults_.writer(),
                clearFaultsRequests_.reader()),
      vehicle_(clock_, vehicleState_.writer(), bus_, interfaceStatus_),
      airConditioning_(clock_, dispatcher_, vehicleState_.reader(), engineUnit_.reader(), batteryUnit_.reader(), bus_,
                       interfaceStatus_, airConditioningFaults_.writer(), clearFaultsRequests_.reader()),
      dashboard_(bus_, interfaceStatus_),
      initiatedBit_(clock_, bus_, interfaceStatus_),
      scheduler_(clock_, kCyclePeriod, liveness),
      healthCounters_(scheduler_, bus_, rxThread_, interfaceStatus_),
      health_(clock_, healthCounters_, healthFaults_.writer(), clearFaultsRequests_.reader()),
      dtcFile_(dtcFilePath_),
      dtcWriter_(dtcFile_),
      dtcRecorder_(wallClock_, dtcStore_, dtcWriter_),
      diagnostics_(clock_, dispatcher_, bus_, interfaceStatus_, dtcStore_, clearFaultsRequests_.writer()),
      faultSources_{{
          {"Central computer", &healthFaults_, detail::healthDtcs(), nullptr, comm::EBitTarget::kNone},
          {"Engine", &engineFaults_, detail::engineDtcs(), &engine_, comm::EBitTarget::kEngine},
          {"Brakes", &brakeFaults_, detail::brakesDtcs(), &brakes_, comm::EBitTarget::kBrakes},
          {"Battery", &batteryFaults_, detail::batteryDtcs(), &battery_, comm::EBitTarget::kBattery},
          {"Doors", &doorFaults_, detail::doorsDtcs(), &doors_, comm::EBitTarget::kDoors},
          {"Lighting", &lightingFaults_, detail::lightingDtcs(), &lighting_, comm::EBitTarget::kLighting},
          {"Air conditioning", &airConditioningFaults_, detail::airConditioningDtcs(), &airConditioning_,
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
    loadFaultConfiguration();
    return setFaultSeverities() && addFaultSources() && initTasks() && registerTasks() && startCommunication();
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

//    Load the fault configuration (SW_CFG_003). Without a file the defaults are used; a rejected file also
//    leaves the defaults, and the health monitor reports it (SW_CFG_002, SW_HLT_007).
void CCentralVehicleComputer::loadFaultConfiguration() {
    switch (faultConfiguration_.load(faultConfigurationPath_)) {
        case diagnostics::EConfigurationResult::kLoaded:
            std::printf("Loaded the fault configuration from %s\n", faultConfigurationPath_);
            break;
        case diagnostics::EConfigurationResult::kNoFile:
            std::printf("No fault configuration at %s; using the default severities\n", faultConfigurationPath_);
            break;
        case diagnostics::EConfigurationResult::kInvalid:
            if (faultConfiguration_.errorLine() != 0U) {
                std::fprintf(stderr, "warning: %s rejected at line %zu: %s; using the default severities\n",
                             faultConfigurationPath_, faultConfiguration_.errorLine(),
                             diagnostics::describe(faultConfiguration_.error()));
            } else {
                std::fprintf(stderr, "warning: %s rejected: %s; using the default severities\n",
                             faultConfigurationPath_, diagnostics::describe(faultConfiguration_.error()));
            }
            health_.reportInvalidConfiguration();
            break;
    }
}

//    Give every fault source the severities of its faults (ADR 0023).
bool CCentralVehicleComputer::setFaultSeverities() {
    for (const SFaultSource& source : faultSources_) {
        const faults::SUnitFaultSeverities severities = severitiesOf(source.dtcs, faultConfiguration_);
        const bool set = source.manager != nullptr ? source.manager->setFaultSeverities(severities)
                                                   : health_.setFaultSeverities(severities);
        if (!set) {
            std::fprintf(stderr, "failed to set the fault severities of %s\n", source.name);
            return false;
        }
    }
    return true;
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
    const auto faultsReader = source.faults->reader();
    return vehicle_.addUnit(faultsReader) && dashboard_.addUnit(faultsReader, source.dtcs) &&
           dtcRecorder_.addUnit(faultsReader, source.dtcs) &&
           (source.bitTarget == comm::EBitTarget::kNone || initiatedBit_.addUnit(source.bitTarget, faultsReader));
}

//    Connect the initiated self-test to the diagnostic server, then initialise every task in execution order
//    (ADR 0020); each manager registers its identifiers with the dispatcher.
bool CCentralVehicleComputer::initTasks() {
    if (!diagnostics_.setInitiatedBit(initiatedBit_)) {
        std::fprintf(stderr, "failed to connect the initiated self-test to the diagnostic server\n");
        return false;
    }
    for (const STask& entry : tasks_) {
        if (!entry.task->init()) {
            std::fprintf(stderr, "%s: failed to initialise\n", entry.name);
            return false;
        }
    }
    return true;
}

// 3. Register every task with the scheduler, in the same order.
bool CCentralVehicleComputer::registerTasks() {
    // NOLINTNEXTLINE(readability-use-anyofallof): std::all_of() cannot tell which task failed.
    for (const STask& entry : tasks_) {
        if (!scheduler_.registerTask(*entry.task)) {
            std::fprintf(stderr, "%s: failed to register with the scheduler\n", entry.name);
            return false;
        }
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
    for (const SFaultSource& source : faultSources_) {
        if (source.manager != nullptr) {
            std::printf("%s: %llu corrupted, %llu repeated, %llu lost%s\n", source.name,
                        toUll(source.manager->corruptedMessages()), toUll(source.manager->repeatedMessages()),
                        toUll(source.manager->lostMessages()), source.manager->isUnitSilent() ? ", silent" : "");
        }
        printFaults(source.name, source.faults->reader().value());
    }
    std::printf("Vehicle state: %s\n", vehicleStateText(vehicleState_.reader().value()));
    std::printf(
        "Failed sends: LIGHT_COMMAND %llu, AC_COMMAND %llu, VEHICLE_STATE %llu, DASHBOARD_STATUS %llu, "
        "BIT_REQUEST %llu\n",
        toUll(lighting_.failedSends()), toUll(airConditioning_.failedSends()), toUll(vehicle_.failedSends()),
        toUll(dashboard_.failedSends()), toUll(initiatedBit_.failedSends()));
    std::printf("Stored DTCs: %zu (%llu not stored, store full); file %s %s, %llu failed writes\n",
                dtcStore_.snapshot().count, toUll(dtcStore_.notStored()), dtcFilePath_,
                dtcsSaved ? "saved" : "NOT saved", toUll(dtcWriter_.failedWrites()));
    std::printf("CAN interface: %s; %llu bus-offs%s\n",
                interfaceStatus_.get() == comm::EInterfaceStatus::kLost ? "lost" : "available",
                toUll(bus_.busOffCount()), bus_.isBusOff() ? ", bus-off now" : "");
}

}  // namespace cvc::app
