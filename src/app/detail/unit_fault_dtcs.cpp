#include "app/detail/unit_fault_dtcs.hpp"

#include <cassert>
#include <cstddef>
#include <initializer_list>

#include "app/dtc_assignments.hpp"
#include "managers/air_conditioning_manager.hpp"
#include "managers/battery_manager.hpp"
#include "managers/brakes_manager.hpp"
#include "managers/doors_manager.hpp"
#include "managers/engine_manager.hpp"
#include "managers/health_monitor.hpp"
#include "managers/lighting_manager.hpp"

namespace cvc::app::detail {

namespace {

using diagnostics::kNoDtc;
using diagnostics::SUnitDtcs;
using diagnostics::TDtcCode;
using managers::CAirConditioningManager;
using managers::CBatteryManager;
using managers::CBrakesManager;
using managers::CDoorsManager;
using managers::CEngineManager;
using managers::CHealthMonitor;
using managers::CLightingManager;

// One fault of a unit, by its index in SUnitFaults, and its DTC.
struct SFaultDtc {
    std::size_t fault = 0U;
    TDtcCode dtc = kNoDtc;
};

SUnitDtcs unitDtcs(TDtcCode silence, TDtcCode selfTest, std::initializer_list<SFaultDtc> faults) noexcept {
    SUnitDtcs dtcs;
    dtcs.silence = silence;
    dtcs.selfTest = selfTest;
    for (const SFaultDtc& entry : faults) {
        assert(entry.fault < SUnitDtcs::kMaxFaults && "fault index out of range");
        dtcs.faults[entry.fault] = entry.dtc;
    }
    return dtcs;
}

}  // namespace

SUnitDtcs healthDtcs() noexcept {
    return unitDtcs(kNoDtc, kNoDtc,
                    {{CHealthMonitor::kInterfaceLost, dtc::kCanBusLost},
                     {CHealthMonitor::kOverruns, dtc::kRepeatedOverruns},
                     {CHealthMonitor::kReceiveLosses, dtc::kReceivedFramesLost},
                     {CHealthMonitor::kInvalidConfiguration, dtc::kInvalidConfiguration},
                     {CHealthMonitor::kBusOff, dtc::kCanBusOff}});
}

SUnitDtcs engineDtcs() noexcept {
    return unitDtcs(dtc::kEngineSilent, dtc::kEngineSelfTestFailed,
                    {{CEngineManager::kEngineFaultReported, dtc::kEngineFaultReported},
                     {CEngineManager::kCoolantTempHigh, dtc::kCoolantTempHigh},
                     {CEngineManager::kImplausibleSpeed, dtc::kImplausibleEngineSpeed}});
}

SUnitDtcs brakesDtcs() noexcept {
    return unitDtcs(dtc::kBrakesSilent, dtc::kBrakesSelfTestFailed,
                    {{CBrakesManager::kAbsFault, dtc::kAbsFault},
                     {CBrakesManager::kImplausiblePressure, dtc::kImplausibleBrakePressure}});
}

SUnitDtcs batteryDtcs() noexcept {
    return unitDtcs(dtc::kBatterySilent, dtc::kBatterySelfTestFailed,
                    {{CBatteryManager::kVoltageLow, dtc::kBatteryVoltageLow},
                     {CBatteryManager::kVoltageHigh, dtc::kBatteryVoltageHigh}});
}

SUnitDtcs doorsDtcs() noexcept {
    return unitDtcs(dtc::kDoorsSilent, dtc::kDoorsSelfTestFailed,
                    {{CDoorsManager::kDoorOpenWhileMoving, dtc::kDoorOpenWhileMoving}});
}

SUnitDtcs lightingDtcs() noexcept {
    return unitDtcs(dtc::kLightingSilent, dtc::kLightingSelfTestFailed,
                    {{CLightingManager::kBrakeLightBulbFault, dtc::kBrakeLightBulbFault},
                     {CLightingManager::kCommandNotFollowed, dtc::kBrakeLightsNotFollowing}});
}

SUnitDtcs airConditioningDtcs() noexcept {
    return unitDtcs(dtc::kAirConditioningSilent, dtc::kAirConditioningSelfTestFailed,
                    {{CAirConditioningManager::kCompressorNotAllowed, dtc::kCompressorNotAllowed}});
}

}  // namespace cvc::app::detail
