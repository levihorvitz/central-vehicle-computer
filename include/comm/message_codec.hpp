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

// [SW_CODEC_001] [SW_CODEC_006]
struct SEngineStatus {
    static constexpr TMessageId kId = 0x100U;
    std::optional<float> engineSpeedRpm{};
    float coolantTempDegC{};
    std::optional<EEngineState> engineState{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SEngineStatus& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SEngineStatus& message, TPayload& payload) noexcept;

// [SW_CODEC_001] [SW_CODEC_006]
struct SBrakeStatus {
    static constexpr TMessageId kId = 0x110U;
    bool brakePedalPressed{};
    bool absActive{};
    bool absFault{};
    std::optional<float> brakePressureBar{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SBrakeStatus& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SBrakeStatus& message, TPayload& payload) noexcept;

// [SW_CODEC_001] [SW_CODEC_006]
struct SLightStatus {
    static constexpr TMessageId kId = 0x120U;
    bool brakeLightsOn{};
    bool lowBeamOn{};
    bool brakeLightBulbFault{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SLightStatus& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SLightStatus& message, TPayload& payload) noexcept;

// [SW_CODEC_001] [SW_CODEC_006]
struct SLightCommand {
    static constexpr TMessageId kId = 0x200U;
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
    static constexpr TMessageId kId = 0x210U;
    EVehicleState vehicleState{};
};

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_003] [SW_CODEC_007]
void decode(const TPayload& payload, SVehicleState& message) noexcept;

// [SW_CODEC_001] [SW_CODEC_002] [SW_CODEC_004] [SW_CODEC_005] [SW_CODEC_007]
[[nodiscard]]
EEncodeResult encode(const SVehicleState& message, TPayload& payload) noexcept;

}  // namespace cvc::comm
