#pragma once

#include <array>

#include "app/dtc_assignments.hpp"
#include "diagnostics/fault_configuration.hpp"
#include "faults/fault_severity.hpp"

// The configurable faults of the central computer, by DTC: the severity each has without a fault
// configuration file, and the lowest severity a file may give it (ADR 0023). The defaults are the severities
// the requirements of each manager state.
namespace cvc::app {

inline constexpr std::array<diagnostics::SFaultDefinition, 26> kFaultDefinitions{{
    // Central computer (health monitor).
    {dtc::kCanBusLost, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kInfo},         // SW_HLT_001
    {dtc::kRepeatedOverruns, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},   // SW_HLT_002
    {dtc::kReceivedFramesLost, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},  // SW_HLT_003
    // Engine. A silent engine unit, or one that failed its self-test, is never less than Critical.
    {dtc::kEngineSilent, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kCritical},          // SW_ENG_003
    {dtc::kEngineSelfTestFailed, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kCritical},  // SW_MGR_011
    {dtc::kEngineFaultReported, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kInfo},       // SW_ENG_004
    {dtc::kCoolantTempHigh, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},           // SW_ENG_005
    {dtc::kImplausibleEngineSpeed, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},     // SW_ENG_007
    // Brakes. A silent brake unit, or one that failed its self-test, is never less than Critical.
    {dtc::kBrakesSilent, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kCritical},          // SW_BRK_003
    {dtc::kBrakesSelfTestFailed, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kCritical},  // SW_MGR_011
    {dtc::kAbsFault, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},                  // SW_BRK_004
    {dtc::kImplausibleBrakePressure, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},   // SW_BRK_006
    // Lighting.
    {dtc::kLightingSilent, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},           // SW_LGT_006
    {dtc::kLightingSelfTestFailed, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},   // SW_MGR_011
    {dtc::kBrakeLightBulbFault, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},      // SW_LGT_007
    {dtc::kBrakeLightsNotFollowing, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},  // SW_LGT_009
    // Battery.
    {dtc::kBatterySilent, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},          // SW_BAT_002
    {dtc::kBatterySelfTestFailed, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},  // SW_MGR_011
    {dtc::kBatteryVoltageLow, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},      // SW_BAT_003
    {dtc::kBatteryVoltageHigh, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},    // SW_BAT_004
    // Doors.
    {dtc::kDoorsSilent, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},          // SW_DOR_002
    {dtc::kDoorsSelfTestFailed, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},  // SW_MGR_011
    {dtc::kDoorOpenWhileMoving, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},  // SW_DOR_003
    // Air conditioning.
    {dtc::kAirConditioningSilent, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},  // SW_AC_003
    {dtc::kAirConditioningSelfTestFailed, faults::EFaultSeverity::kWarning,
     faults::EFaultSeverity::kInfo},                                                                // SW_MGR_011
    {dtc::kCompressorNotAllowed, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},  // SW_AC_004
}};

// The fault of a rejected configuration file is not in the file: when it is active, the file is not used.
inline constexpr faults::EFaultSeverity kInvalidConfigurationSeverity = faults::EFaultSeverity::kWarning;  // SW_HLT_007

}  // namespace cvc::app
