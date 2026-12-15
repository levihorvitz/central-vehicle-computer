// Generated from config/faults.xml by tools/fault_table_generator. Do not edit by hand.
#pragma once

#include <array>

#include "app/dtc_assignments.hpp"
#include "diagnostics/fault_configuration.hpp"
#include "faults/fault_severity.hpp"

// The configurable faults of the central computer, by DTC: the severity each has without a fault
// configuration file, and the lowest severity a file may give it (ADR 0023). The defaults are the severities
// the requirements of each manager state.
namespace cvc::app {

inline constexpr std::array<diagnostics::SFaultDefinition, 27> kFaultDefinitions{{
    // Central computer.
    // U0001 High speed CAN communication bus (interface lost). SW_HLT_001
    {dtc::kCanBusLost, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kInfo},
    // P0606 Control module processor (repeated cycle overruns). SW_HLT_002
    {dtc::kRepeatedOverruns, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},
    // U1001 Received CAN frames lost. SW_HLT_003
    {dtc::kReceivedFramesLost, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // U0073 Control module communication bus off. SW_HLT_008
    {dtc::kCanBusOff, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kInfo},
    // Engine.
    // U0100 Lost communication with engine control module. SW_ENG_003
    {dtc::kEngineSilent, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kCritical},
    // P1002 Engine unit self-test failed. SW_MGR_011
    {dtc::kEngineSelfTestFailed, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kCritical},
    // P1001 Engine unit reports a fault. SW_ENG_004
    {dtc::kEngineFaultReported, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kInfo},
    // P0217 Engine coolant over temperature condition. SW_ENG_005
    {dtc::kCoolantTempHigh, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},
    // P1003 Engine speed implausible for the engine state. SW_ENG_007
    {dtc::kImplausibleEngineSpeed, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // Brakes.
    // U0121 Lost communication with ABS control module. SW_BRK_003
    {dtc::kBrakesSilent, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kCritical},
    // C1002 Brake unit self-test failed. SW_MGR_011
    {dtc::kBrakesSelfTestFailed, faults::EFaultSeverity::kCritical, faults::EFaultSeverity::kCritical},
    // C1001 ABS fault reported. SW_BRK_004
    {dtc::kAbsFault, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},
    // C1003 Brake pressure implausible for the pedal. SW_BRK_006
    {dtc::kImplausibleBrakePressure, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // Lighting.
    // U0140 Lost communication with body control module. SW_LGT_006
    {dtc::kLightingSilent, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},
    // B1002 Lighting unit self-test failed. SW_MGR_011
    {dtc::kLightingSelfTestFailed, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},
    // B1001 Brake light bulb fault. SW_LGT_007
    {dtc::kBrakeLightBulbFault, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},
    // B1003 Brake lights do not follow the command. SW_LGT_009
    {dtc::kBrakeLightsNotFollowing, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},
    // Battery.
    // U1101 Lost communication with battery monitor. SW_BAT_002
    {dtc::kBatterySilent, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // P1101 Battery unit self-test failed. SW_MGR_011
    {dtc::kBatterySelfTestFailed, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // P0562 System voltage low. SW_BAT_003
    {dtc::kBatteryVoltageLow, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // P0563 System voltage high. SW_BAT_004
    {dtc::kBatteryVoltageHigh, faults::EFaultSeverity::kDegraded, faults::EFaultSeverity::kInfo},
    // Doors.
    // U0199 Lost communication with door control module A. SW_DOR_002
    {dtc::kDoorsSilent, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // B1101 Door unit self-test failed. SW_MGR_011
    {dtc::kDoorsSelfTestFailed, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // B1102 Door open while the vehicle is moving. SW_DOR_003
    {dtc::kDoorOpenWhileMoving, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // Air conditioning.
    // U0164 Lost communication with HVAC control module. SW_AC_003
    {dtc::kAirConditioningSilent, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // B1201 Air conditioning unit self-test failed. SW_MGR_011
    {dtc::kAirConditioningSelfTestFailed, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
    // B1202 A/C compressor runs while not allowed. SW_AC_004
    {dtc::kCompressorNotAllowed, faults::EFaultSeverity::kWarning, faults::EFaultSeverity::kInfo},
}};

// P0602 Control module programming error (fault configuration rejected): not in the configuration file. SW_HLT_007
inline constexpr faults::EFaultSeverity kInvalidConfigurationSeverity = faults::EFaultSeverity::kWarning;

}  // namespace cvc::app
