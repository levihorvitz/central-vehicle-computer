#pragma once

#include <array>

#include "diagnostics/dtc.hpp"

// The DTC of every fault (SW_DIAG_001). SAE-defined codes where one fits; manufacturer-specific codes
// (first digit 1) for the rest.
namespace cvc::app::dtc {

using diagnostics::makeDtc;
using diagnostics::TDtcCode;

inline constexpr TDtcCode kCanBusLost = makeDtc('U', 0x0001U);
inline constexpr TDtcCode kRepeatedOverruns = makeDtc('P', 0x0606U);
inline constexpr TDtcCode kReceivedFramesLost = makeDtc('U', 0x1001U);

inline constexpr TDtcCode kEngineSilent = makeDtc('U', 0x0100U);
inline constexpr TDtcCode kEngineFaultReported = makeDtc('P', 0x1001U);
inline constexpr TDtcCode kEnginePowerOnBit = makeDtc('P', 0x1002U);
inline constexpr TDtcCode kImplausibleEngineSpeed = makeDtc('P', 0x1003U);
inline constexpr TDtcCode kCoolantTempHigh = makeDtc('P', 0x0217U);

inline constexpr TDtcCode kBrakesSilent = makeDtc('U', 0x0121U);
inline constexpr TDtcCode kAbsFault = makeDtc('C', 0x1001U);
inline constexpr TDtcCode kBrakesPowerOnBit = makeDtc('C', 0x1002U);
inline constexpr TDtcCode kImplausibleBrakePressure = makeDtc('C', 0x1003U);

inline constexpr TDtcCode kLightingSilent = makeDtc('U', 0x0140U);
inline constexpr TDtcCode kBrakeLightBulbFault = makeDtc('B', 0x1001U);
inline constexpr TDtcCode kLightingPowerOnBit = makeDtc('B', 0x1002U);
inline constexpr TDtcCode kBrakeLightsNotFollowing = makeDtc('B', 0x1003U);

struct SDescription {
    TDtcCode code;
    const char* text;
};

inline constexpr std::array<SDescription, 16> kDescriptions{{
    {kCanBusLost, "High speed CAN communication bus (interface lost)"},
    {kRepeatedOverruns, "Control module processor (repeated cycle overruns)"},
    {kReceivedFramesLost, "Received CAN frames lost"},
    {kEngineSilent, "Lost communication with engine control module"},
    {kEngineFaultReported, "Engine unit reports a fault"},
    {kEnginePowerOnBit, "Engine unit power-on self-test failed"},
    {kImplausibleEngineSpeed, "Engine speed implausible for the engine state"},
    {kCoolantTempHigh, "Engine coolant over temperature condition"},
    {kBrakesSilent, "Lost communication with ABS control module"},
    {kAbsFault, "ABS fault reported"},
    {kBrakesPowerOnBit, "Brake unit power-on self-test failed"},
    {kImplausibleBrakePressure, "Brake pressure implausible for the pedal"},
    {kLightingSilent, "Lost communication with body control module"},
    {kBrakeLightBulbFault, "Brake light bulb fault"},
    {kLightingPowerOnBit, "Lighting unit power-on self-test failed"},
    {kBrakeLightsNotFollowing, "Brake lights do not follow the command"},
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
