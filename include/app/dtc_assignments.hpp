// Generated from config/faults.xml by tools/fault_table_generator. Do not edit by hand.
#pragma once

#include <array>

#include "diagnostics/dtc.hpp"

// The DTC of every fault (SW_DIAG_001). SAE-defined codes where one fits; manufacturer-specific codes
// (first digit 1) for the rest.
namespace cvc::app::dtc {

using diagnostics::makeDtc;
using diagnostics::TDtcCode;

// Central computer.
inline constexpr TDtcCode kCanBusLost = makeDtc('U', 0x0001U);
inline constexpr TDtcCode kRepeatedOverruns = makeDtc('P', 0x0606U);
inline constexpr TDtcCode kReceivedFramesLost = makeDtc('U', 0x1001U);
inline constexpr TDtcCode kInvalidConfiguration = makeDtc('P', 0x0602U);
inline constexpr TDtcCode kCanBusOff = makeDtc('U', 0x0073U);

// Engine.
inline constexpr TDtcCode kEngineSilent = makeDtc('U', 0x0100U);
inline constexpr TDtcCode kEngineSelfTestFailed = makeDtc('P', 0x1002U);
inline constexpr TDtcCode kEngineFaultReported = makeDtc('P', 0x1001U);
inline constexpr TDtcCode kCoolantTempHigh = makeDtc('P', 0x0217U);
inline constexpr TDtcCode kImplausibleEngineSpeed = makeDtc('P', 0x1003U);

// Brakes.
inline constexpr TDtcCode kBrakesSilent = makeDtc('U', 0x0121U);
inline constexpr TDtcCode kBrakesSelfTestFailed = makeDtc('C', 0x1002U);
inline constexpr TDtcCode kAbsFault = makeDtc('C', 0x1001U);
inline constexpr TDtcCode kImplausibleBrakePressure = makeDtc('C', 0x1003U);

// Lighting.
inline constexpr TDtcCode kLightingSilent = makeDtc('U', 0x0140U);
inline constexpr TDtcCode kLightingSelfTestFailed = makeDtc('B', 0x1002U);
inline constexpr TDtcCode kBrakeLightBulbFault = makeDtc('B', 0x1001U);
inline constexpr TDtcCode kBrakeLightsNotFollowing = makeDtc('B', 0x1003U);

// Battery.
inline constexpr TDtcCode kBatterySilent = makeDtc('U', 0x1101U);
inline constexpr TDtcCode kBatterySelfTestFailed = makeDtc('P', 0x1101U);
inline constexpr TDtcCode kBatteryVoltageLow = makeDtc('P', 0x0562U);
inline constexpr TDtcCode kBatteryVoltageHigh = makeDtc('P', 0x0563U);

// Doors.
inline constexpr TDtcCode kDoorsSilent = makeDtc('U', 0x0199U);
inline constexpr TDtcCode kDoorsSelfTestFailed = makeDtc('B', 0x1101U);
inline constexpr TDtcCode kDoorOpenWhileMoving = makeDtc('B', 0x1102U);

// Air conditioning.
inline constexpr TDtcCode kAirConditioningSilent = makeDtc('U', 0x0164U);
inline constexpr TDtcCode kAirConditioningSelfTestFailed = makeDtc('B', 0x1201U);
inline constexpr TDtcCode kCompressorNotAllowed = makeDtc('B', 0x1202U);

struct SDescription {
    TDtcCode code;
    const char* text;
};

inline constexpr std::array<SDescription, 28> kDescriptions{{
    {kCanBusLost, "High speed CAN communication bus (interface lost)"},
    {kRepeatedOverruns, "Control module processor (repeated cycle overruns)"},
    {kReceivedFramesLost, "Received CAN frames lost"},
    {kInvalidConfiguration, "Control module programming error (fault configuration rejected)"},
    {kCanBusOff, "Control module communication bus off"},
    {kEngineSilent, "Lost communication with engine control module"},
    {kEngineSelfTestFailed, "Engine unit self-test failed"},
    {kEngineFaultReported, "Engine unit reports a fault"},
    {kCoolantTempHigh, "Engine coolant over temperature condition"},
    {kImplausibleEngineSpeed, "Engine speed implausible for the engine state"},
    {kBrakesSilent, "Lost communication with ABS control module"},
    {kBrakesSelfTestFailed, "Brake unit self-test failed"},
    {kAbsFault, "ABS fault reported"},
    {kImplausibleBrakePressure, "Brake pressure implausible for the pedal"},
    {kLightingSilent, "Lost communication with body control module"},
    {kLightingSelfTestFailed, "Lighting unit self-test failed"},
    {kBrakeLightBulbFault, "Brake light bulb fault"},
    {kBrakeLightsNotFollowing, "Brake lights do not follow the command"},
    {kBatterySilent, "Lost communication with battery monitor"},
    {kBatterySelfTestFailed, "Battery unit self-test failed"},
    {kBatteryVoltageLow, "System voltage low"},
    {kBatteryVoltageHigh, "System voltage high"},
    {kDoorsSilent, "Lost communication with door control module A"},
    {kDoorsSelfTestFailed, "Door unit self-test failed"},
    {kDoorOpenWhileMoving, "Door open while the vehicle is moving"},
    {kAirConditioningSilent, "Lost communication with HVAC control module"},
    {kAirConditioningSelfTestFailed, "Air conditioning unit self-test failed"},
    {kCompressorNotAllowed, "A/C compressor runs while not allowed"},
}};

// The description of a code, or nullptr for a code not assigned here.
[[nodiscard]]
inline const char* describe(TDtcCode code) noexcept {
    for (const SDescription& description : kDescriptions) {
        if (description.code == code) {
            return description.text;
        }
    }
    return nullptr;
}

}  // namespace cvc::app::dtc
