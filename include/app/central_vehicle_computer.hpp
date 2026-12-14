#pragma once

#include <array>
#include <cstddef>
#include <string_view>

#include "comm/can_bus.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/can_rx_thread.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "core/clock.hpp"
#include "core/liveness.hpp"
#include "core/scheduler.hpp"
#include "core/task.hpp"
#include "diagnostics/diagnostic_server.hpp"
#include "diagnostics/dtc_file.hpp"
#include "diagnostics/dtc_recorder.hpp"
#include "diagnostics/dtc_store.hpp"
#include "diagnostics/dtc_writer.hpp"
#include "diagnostics/fault_configuration.hpp"
#include "diagnostics/initiated_bit_runner.hpp"
#include "diagnostics/system_wall_clock.hpp"
#include "diagnostics/unit_dtcs.hpp"
#include "managers/air_conditioning_manager.hpp"
#include "managers/battery_manager.hpp"
#include "managers/brakes_manager.hpp"
#include "managers/dashboard_manager.hpp"
#include "managers/doors_manager.hpp"
#include "managers/engine_manager.hpp"
#include "managers/health_monitor.hpp"
#include "managers/lighting_manager.hpp"
#include "managers/manager_base.hpp"
#include "managers/system_health_counters.hpp"
#include "managers/vehicle_state_manager.hpp"
#include "shared_buffer/battery_unit_status.hpp"
#include "shared_buffer/brake_unit_status.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/door_unit_status.hpp"
#include "shared_buffer/engine_unit_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"
#include "shared_buffer/vehicle_state.hpp"

namespace cvc::app {

// The central vehicle computer: owns every component and wires them together, starts them in a fixed
// order, runs the cycle until requestStop(), and shuts them down (docs/design/main.md). The program only
// chooses the clock, the bus and the arguments, and calls run().
class CCentralVehicleComputer final {
public:
    // interfaceName, dtcFilePath and faultConfigurationPath must outlive the object (the program passes argv or
    // constants). liveness, if given, is notified at the end of every cycle (the software-in-the-loop test uses
    // it).
    CCentralVehicleComputer(core::IClock& clock, comm::ICanBus& bus, std::string_view interfaceName,
                            const char* dtcFilePath, const char* faultConfigurationPath,
                            core::ILivenessListener* liveness = nullptr) noexcept;

    CCentralVehicleComputer(const CCentralVehicleComputer&) = delete;
    CCentralVehicleComputer& operator=(const CCentralVehicleComputer&) = delete;
    CCentralVehicleComputer(CCentralVehicleComputer&&) = delete;
    CCentralVehicleComputer& operator=(CCentralVehicleComputer&&) = delete;
    ~CCentralVehicleComputer() = default;

    // Starts up, runs the cycle until requestStop(), shuts down and prints a summary. Returns false if the
    // start-up failed; the reason is printed to stderr and nothing is left running.
    [[nodiscard]]
    bool run();

    // Asks run() to shut down after the current cycle. Only stores an atomic flag, so it is safe from any
    // thread and from a signal handler.
    void requestStop() noexcept;

private:
    // One source of faults: the health monitor or a vehicle unit's manager.
    struct SFaultSource {
        const char* name = "";
        shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>* faults = nullptr;
        diagnostics::SUnitDtcs dtcs{};
        managers::CManagerBase* manager = nullptr;             // nullptr: not a vehicle unit (the health monitor).
        comm::EBitTarget bitTarget = comm::EBitTarget::kNone;  // kNone: no initiated self-test.
    };

    // One task of the cycle. The table of tasks is in execution order: the order of init() and of the
    // scheduler (ADR 0020).
    struct STask {
        const char* name = "";
        core::ITask* task = nullptr;
    };

    static constexpr std::size_t kFaultSourceCount = 7U;
    static constexpr std::size_t kTaskCount = 13U;

    [[nodiscard]]
    bool startUp();
    void loadStoredDtcs();
    void loadFaultConfiguration();
    [[nodiscard]]
    bool setFaultSeverities();
    [[nodiscard]]
    bool addFaultSources();
    [[nodiscard]]
    bool addFaultSource(const SFaultSource& source);
    [[nodiscard]]
    bool initTasks();
    [[nodiscard]]
    bool registerTasks();
    [[nodiscard]]
    bool startCommunication();
    // Returns whether the stored DTCs were written to the DTC file.
    [[nodiscard]]
    bool shutDown();
    void printSummary(bool dtcsSaved) const;

    // Declared in construction order: each component is built after everything it refers to.
    core::IClock& clock_;
    comm::ICanBus& bus_;
    const std::string_view interfaceName_;
    const char* const dtcFilePath_;
    const char* const faultConfigurationPath_;
    diagnostics::CFaultConfiguration faultConfiguration_;

    comm::TCanRxQueue rxQueue_{};
    comm::CInterfaceStatus interfaceStatus_{};
    comm::CCanRxThread rxThread_;
    comm::CCanRxDispatcher dispatcher_;
    shared_buffer::TClearFaultsRequests clearFaultsRequests_{};

    shared_buffer::CStatusEntry<shared_buffer::SEngineUnitStatus> engineUnit_{};
    shared_buffer::CStatusEntry<shared_buffer::SUnitFaults> engineFaults_{};
    managers::CEngineManager engine_;
    shared_buffer::CStatusEntry<shared_buffer::SBrakeUnitStatus> brakeUnit_{};
    shared_buffer::CStatusEntry<shared_buffer::SUnitFaults> brakeFaults_{};
    managers::CBrakesManager brakes_;
    shared_buffer::CStatusEntry<shared_buffer::SBatteryUnitStatus> batteryUnit_{};
    shared_buffer::CStatusEntry<shared_buffer::SUnitFaults> batteryFaults_{};
    managers::CBatteryManager battery_;
    shared_buffer::CStatusEntry<shared_buffer::SDoorUnitStatus> doorUnit_{};
    shared_buffer::CStatusEntry<shared_buffer::SUnitFaults> doorFaults_{};
    managers::CDoorsManager doors_;
    shared_buffer::CStatusEntry<shared_buffer::SUnitFaults> lightingFaults_{};
    managers::CLightingManager lighting_;
    shared_buffer::CStatusEntry<shared_buffer::EVehicleState> vehicleState_{};
    managers::CVehicleStateManager vehicle_;
    shared_buffer::CStatusEntry<shared_buffer::SUnitFaults> airConditioningFaults_{};
    managers::CAirConditioningManager airConditioning_;
    managers::CDashboardManager dashboard_;
    diagnostics::CInitiatedBitRunner initiatedBit_;

    core::CCyclicScheduler scheduler_;
    const managers::CSystemHealthCounters healthCounters_;
    shared_buffer::CStatusEntry<shared_buffer::SUnitFaults> healthFaults_{};
    managers::CHealthMonitor health_;

    const diagnostics::CSystemWallClock wallClock_{};
    diagnostics::CDtcStore dtcStore_{};
    const diagnostics::CDtcFile dtcFile_;
    diagnostics::CDtcWriter dtcWriter_;
    diagnostics::CDtcRecorder dtcRecorder_;
    diagnostics::CDiagnosticServer diagnostics_;

    const std::array<SFaultSource, kFaultSourceCount> faultSources_;
    const std::array<STask, kTaskCount> tasks_;
};

}  // namespace cvc::app
