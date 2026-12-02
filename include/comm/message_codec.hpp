// Generated from icd/central_vehicle_computer.dbc. Do not edit by hand.
#pragma once

#include <cstdint>
#include <optional>

#include "comm/can_frame.hpp"

namespace cvc::comm {

enum class EEncodeResult : std::uint8_t {
    kOk,
    kInvalidValue,
};

enum class EEngineState : std::uint8_t {
    kOff = 0U,
    kRunning = 1U,
    kFault = 2U,
};

enum class EEngineBitStatus : std::uint8_t {
    kRunning = 0U,
    kPassed = 1U,
    kFailed = 2U,
};

// [SW_CODEC_001] [SW_CODEC_006]
struct SEngineStatus {
    static constexpr TMessageId kId = 0x300U;
    std::optional<float> engineSpeedRpm{};
    float coolantTempDegC{};
    std::optional<EEngineState> engineState{};
    std::optional<EEngineBitStatus> engineBitStatus{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SEngineStatus& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SEngineStatus& message, TPayload& payload) noexcept;

enum class EBrakeBitStatus : std::uint8_t {
    kRunning = 0U,
    kPassed = 1U,
    kFailed = 2U,
};

// [SW_CODEC_001] [SW_CODEC_006]
struct SBrakeStatus {
    static constexpr TMessageId kId = 0x100U;
    bool brakePedalPressed{};
    bool absActive{};
    bool absFault{};
    std::optional<float> brakePressureBar{};
    std::optional<float> vehicleSpeedKmh{};
    std::optional<EBrakeBitStatus> brakeBitStatus{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SBrakeStatus& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SBrakeStatus& message, TPayload& payload) noexcept;

enum class ELightBitStatus : std::uint8_t {
    kRunning = 0U,
    kPassed = 1U,
    kFailed = 2U,
};

// [SW_CODEC_001] [SW_CODEC_006]
struct SLightStatus {
    static constexpr TMessageId kId = 0x310U;
    bool brakeLightsOn{};
    bool lowBeamOn{};
    bool brakeLightBulbFault{};
    std::optional<ELightBitStatus> lightBitStatus{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SLightStatus& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SLightStatus& message, TPayload& payload) noexcept;

// [SW_CODEC_001] [SW_CODEC_006]
struct SLightCommand {
    static constexpr TMessageId kId = 0x110U;
    bool brakeLightsRequest{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SLightCommand& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SLightCommand& message, TPayload& payload) noexcept;

enum class EVehicleState : std::uint8_t {
    kStarting = 0U,
    kNormal = 1U,
    kLimited = 2U,
    kSafe = 3U,
};

// [SW_CODEC_001] [SW_CODEC_006]
struct SVehicleState {
    static constexpr TMessageId kId = 0x200U;
    EVehicleState vehicleState{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SVehicleState& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SVehicleState& message, TPayload& payload) noexcept;

// [SW_CODEC_001] [SW_CODEC_006]
struct SDashboardStatus {
    static constexpr TMessageId kId = 0x210U;
    bool amberLamp{};
    bool redLamp{};
    bool alert{};
    std::optional<float> faultCount{};
    float faultIndex{};
    float faultDtc{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SDashboardStatus& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SDashboardStatus& message, TPayload& payload) noexcept;

enum class EBatteryBitStatus : std::uint8_t {
    kRunning = 0U,
    kPassed = 1U,
    kFailed = 2U,
};

// [SW_CODEC_001] [SW_CODEC_006]
struct SBatteryStatus {
    static constexpr TMessageId kId = 0x320U;
    std::optional<float> batteryVoltageV{};
    std::optional<EBatteryBitStatus> batteryBitStatus{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SBatteryStatus& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SBatteryStatus& message, TPayload& payload) noexcept;

enum class EDoorBitStatus : std::uint8_t {
    kRunning = 0U,
    kPassed = 1U,
    kFailed = 2U,
};

// [SW_CODEC_001] [SW_CODEC_006]
struct SDoorStatus {
    static constexpr TMessageId kId = 0x330U;
    bool driverDoorOpen{};
    bool passengerDoorOpen{};
    bool rearLeftDoorOpen{};
    bool rearRightDoorOpen{};
    std::optional<EDoorBitStatus> doorBitStatus{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SDoorStatus& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SDoorStatus& message, TPayload& payload) noexcept;

enum class EAcBitStatus : std::uint8_t {
    kRunning = 0U,
    kPassed = 1U,
    kFailed = 2U,
};

// [SW_CODEC_001] [SW_CODEC_006]
struct SAcStatus {
    static constexpr TMessageId kId = 0x340U;
    bool compressorOn{};
    float cabinTempDegC{};
    std::optional<EAcBitStatus> acBitStatus{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SAcStatus& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SAcStatus& message, TPayload& payload) noexcept;

// [SW_CODEC_001] [SW_CODEC_006]
struct SAcCommand {
    static constexpr TMessageId kId = 0x230U;
    bool compressorAllowed{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SAcCommand& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SAcCommand& message, TPayload& payload) noexcept;

enum class EBitTarget : std::uint8_t {
    kNone = 0U,
    kEngine = 1U,
    kBrakes = 2U,
    kLighting = 3U,
    kBattery = 4U,
    kDoors = 5U,
    kAirConditioning = 6U,
};

// [SW_CODEC_001] [SW_CODEC_006]
struct SBitRequest {
    static constexpr TMessageId kId = 0x240U;
    std::optional<EBitTarget> bitTarget{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SBitRequest& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SBitRequest& message, TPayload& payload) noexcept;

}  // namespace cvc::comm
