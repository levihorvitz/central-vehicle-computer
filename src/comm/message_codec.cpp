// Generated from icd/central_vehicle_computer.dbc. Do not edit by hand.
#include "comm/message_codec.hpp"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <tuple>

namespace cvc::comm {

namespace {

static_assert(std::tuple_size_v<TPayload> == sizeof(std::uint64_t));

struct SSignalLayout {
    std::uint8_t startBit;
    std::uint64_t mask;
};

[[nodiscard]]
constexpr std::uint64_t placedMask(const SSignalLayout& signal) noexcept {
    return signal.mask << signal.startBit;
}

[[nodiscard]]
std::uint64_t loadIntel(const TPayload& payload) noexcept {
    std::uint64_t frame = 0U;
    for (std::size_t i = 0U; i < payload.size(); ++i) {
        frame |= static_cast<std::uint64_t>(payload[i]) << (8U * i);
    }
    return frame;
}

void storeIntel(std::uint64_t frame, TPayload& payload) noexcept {
    for (std::size_t i = 0U; i < payload.size(); ++i) {
        payload[i] = static_cast<std::uint8_t>(frame >> (8U * i));
    }
}

[[nodiscard]]
std::uint64_t getRaw(std::uint64_t frame, const SSignalLayout& signal) noexcept {
    return (frame >> signal.startBit) & signal.mask;
}

void setRaw(std::uint64_t& frame, const SSignalLayout& signal, std::uint64_t raw) noexcept {
    frame |= (raw & signal.mask) << signal.startBit;
}

[[nodiscard]]
float toPhysical(std::uint64_t raw, float scale, float offset) noexcept {
    return static_cast<float>(raw) * scale + offset;
}

[[nodiscard]]
std::uint64_t toRaw(float physical, float scale, float offset) noexcept {
    // std::lrint rounds halfway values to even in the default rounding mode, as cantools does.
    return static_cast<std::uint64_t>(std::lrint((physical - offset) / scale));
}

constexpr SSignalLayout kAliveCounter{48U, 0xFU};
constexpr SSignalLayout kCrc{56U, 0xFFU};
constexpr std::uint64_t kE2eBits = placedMask(kAliveCounter) | placedMask(kCrc);

constexpr SSignalLayout kEngineSpeed{0U, 0xFFFFU};
constexpr SSignalLayout kCoolantTemp{16U, 0xFFU};
constexpr SSignalLayout kEngineState{24U, 0x3U};
constexpr SSignalLayout kEngineBitStatus{40U, 0x3U};
constexpr float kEngineSpeedScale = 0.25F;
constexpr float kEngineSpeedOffset = 0.0F;
constexpr float kEngineSpeedMin = 0.0F;
constexpr float kEngineSpeedMax = 8000.0F;
constexpr std::uint64_t kEngineSpeedRawMax = 32000U;
constexpr float kCoolantTempScale = 1.0F;
constexpr float kCoolantTempOffset = -40.0F;
constexpr float kCoolantTempMin = -40.0F;
constexpr float kCoolantTempMax = 215.0F;
constexpr std::uint64_t kEngineStateRawMax = 2U;
constexpr std::uint64_t kEngineBitStatusRawMax = 2U;

constexpr SSignalLayout kBrakePedalPressed{0U, 0x1U};
constexpr SSignalLayout kAbsActive{1U, 0x1U};
constexpr SSignalLayout kAbsFault{2U, 0x1U};
constexpr SSignalLayout kBrakePressure{8U, 0xFFFU};
constexpr SSignalLayout kBrakeBitStatus{40U, 0x3U};
constexpr float kBrakePressureScale = 0.1F;
constexpr float kBrakePressureOffset = 0.0F;
constexpr float kBrakePressureMin = 0.0F;
constexpr float kBrakePressureMax = 250.0F;
constexpr std::uint64_t kBrakePressureRawMax = 2500U;
constexpr std::uint64_t kBrakeBitStatusRawMax = 2U;

constexpr SSignalLayout kBrakeLightsOn{0U, 0x1U};
constexpr SSignalLayout kLowBeamOn{1U, 0x1U};
constexpr SSignalLayout kBrakeLightBulbFault{2U, 0x1U};
constexpr SSignalLayout kLightBitStatus{40U, 0x3U};
constexpr std::uint64_t kLightBitStatusRawMax = 2U;

constexpr SSignalLayout kBrakeLightsRequest{0U, 0x1U};

constexpr SSignalLayout kVehicleState{0U, 0x3U};
constexpr std::uint64_t kVehicleStateRawMax = 3U;

constexpr SSignalLayout kAmberLamp{0U, 0x1U};
constexpr SSignalLayout kRedLamp{1U, 0x1U};
constexpr SSignalLayout kAlert{2U, 0x1U};
constexpr SSignalLayout kFaultCount{8U, 0x3FU};
constexpr SSignalLayout kFaultIndex{16U, 0x1FU};
constexpr SSignalLayout kFaultDtc{24U, 0xFFFFU};
constexpr float kFaultCountScale = 1.0F;
constexpr float kFaultCountOffset = 0.0F;
constexpr float kFaultCountMin = 0.0F;
constexpr float kFaultCountMax = 32.0F;
constexpr std::uint64_t kFaultCountRawMax = 32U;
constexpr float kFaultIndexScale = 1.0F;
constexpr float kFaultIndexOffset = 0.0F;
constexpr float kFaultIndexMin = 0.0F;
constexpr float kFaultIndexMax = 31.0F;
constexpr float kFaultDtcScale = 1.0F;
constexpr float kFaultDtcOffset = 0.0F;
constexpr float kFaultDtcMin = 0.0F;
constexpr float kFaultDtcMax = 65535.0F;

}  // namespace

void decode(const TPayload& payload, SEngineStatus& message) noexcept {
    const std::uint64_t frame = loadIntel(payload);

    message.coolantTempDegC = toPhysical(getRaw(frame, kCoolantTemp), kCoolantTempScale, kCoolantTempOffset);

    const std::uint64_t engineSpeedRaw = getRaw(frame, kEngineSpeed);
    if (engineSpeedRaw <= kEngineSpeedRawMax) {
        message.engineSpeedRpm = toPhysical(engineSpeedRaw, kEngineSpeedScale, kEngineSpeedOffset);
    } else {
        message.engineSpeedRpm = std::nullopt;
    }

    const std::uint64_t engineStateRaw = getRaw(frame, kEngineState);
    if (engineStateRaw <= kEngineStateRawMax) {
        message.engineState = static_cast<EEngineState>(engineStateRaw);
    } else {
        message.engineState = std::nullopt;
    }

    const std::uint64_t engineBitStatusRaw = getRaw(frame, kEngineBitStatus);
    if (engineBitStatusRaw <= kEngineBitStatusRawMax) {
        message.engineBitStatus = static_cast<EEngineBitStatus>(engineBitStatusRaw);
    } else {
        message.engineBitStatus = std::nullopt;
    }
}

EEncodeResult encode(const SEngineStatus& message, TPayload& payload) noexcept {
    if (!message.engineSpeedRpm.has_value()) {
        return EEncodeResult::kInvalidValue;
    }
    const float engineSpeedRpm = *message.engineSpeedRpm;
    const bool engineSpeedInRange = engineSpeedRpm >= kEngineSpeedMin && engineSpeedRpm <= kEngineSpeedMax;
    if (!engineSpeedInRange) {
        return EEncodeResult::kInvalidValue;
    }

    const float coolantTempDegC = message.coolantTempDegC;
    const bool coolantTempInRange = coolantTempDegC >= kCoolantTempMin && coolantTempDegC <= kCoolantTempMax;
    if (!coolantTempInRange) {
        return EEncodeResult::kInvalidValue;
    }

    if (!message.engineState.has_value()) {
        return EEncodeResult::kInvalidValue;
    }
    const std::uint64_t engineStateRaw = static_cast<std::uint64_t>(*message.engineState);
    if (engineStateRaw > kEngineStateRawMax) {
        return EEncodeResult::kInvalidValue;
    }

    if (!message.engineBitStatus.has_value()) {
        return EEncodeResult::kInvalidValue;
    }
    const std::uint64_t engineBitStatusRaw = static_cast<std::uint64_t>(*message.engineBitStatus);
    if (engineBitStatusRaw > kEngineBitStatusRawMax) {
        return EEncodeResult::kInvalidValue;
    }

    std::uint64_t frame = loadIntel(payload) & kE2eBits;

    setRaw(frame, kEngineSpeed, toRaw(engineSpeedRpm, kEngineSpeedScale, kEngineSpeedOffset));
    setRaw(frame, kCoolantTemp, toRaw(coolantTempDegC, kCoolantTempScale, kCoolantTempOffset));
    setRaw(frame, kEngineState, engineStateRaw);
    setRaw(frame, kEngineBitStatus, engineBitStatusRaw);

    storeIntel(frame, payload);
    return EEncodeResult::kOk;
}

void decode(const TPayload& payload, SBrakeStatus& message) noexcept {
    const std::uint64_t frame = loadIntel(payload);

    message.brakePedalPressed = getRaw(frame, kBrakePedalPressed) != 0U;
    message.absActive = getRaw(frame, kAbsActive) != 0U;
    message.absFault = getRaw(frame, kAbsFault) != 0U;

    const std::uint64_t brakePressureRaw = getRaw(frame, kBrakePressure);
    if (brakePressureRaw <= kBrakePressureRawMax) {
        message.brakePressureBar = toPhysical(brakePressureRaw, kBrakePressureScale, kBrakePressureOffset);
    } else {
        message.brakePressureBar = std::nullopt;
    }

    const std::uint64_t brakeBitStatusRaw = getRaw(frame, kBrakeBitStatus);
    if (brakeBitStatusRaw <= kBrakeBitStatusRawMax) {
        message.brakeBitStatus = static_cast<EBrakeBitStatus>(brakeBitStatusRaw);
    } else {
        message.brakeBitStatus = std::nullopt;
    }
}

EEncodeResult encode(const SBrakeStatus& message, TPayload& payload) noexcept {
    if (!message.brakePressureBar.has_value()) {
        return EEncodeResult::kInvalidValue;
    }
    const float brakePressureBar = *message.brakePressureBar;
    const bool brakePressureInRange = brakePressureBar >= kBrakePressureMin && brakePressureBar <= kBrakePressureMax;
    if (!brakePressureInRange) {
        return EEncodeResult::kInvalidValue;
    }

    if (!message.brakeBitStatus.has_value()) {
        return EEncodeResult::kInvalidValue;
    }
    const std::uint64_t brakeBitStatusRaw = static_cast<std::uint64_t>(*message.brakeBitStatus);
    if (brakeBitStatusRaw > kBrakeBitStatusRawMax) {
        return EEncodeResult::kInvalidValue;
    }

    std::uint64_t frame = loadIntel(payload) & kE2eBits;

    setRaw(frame, kBrakePedalPressed, static_cast<std::uint64_t>(message.brakePedalPressed));
    setRaw(frame, kAbsActive, static_cast<std::uint64_t>(message.absActive));
    setRaw(frame, kAbsFault, static_cast<std::uint64_t>(message.absFault));
    setRaw(frame, kBrakePressure, toRaw(brakePressureBar, kBrakePressureScale, kBrakePressureOffset));
    setRaw(frame, kBrakeBitStatus, brakeBitStatusRaw);

    storeIntel(frame, payload);
    return EEncodeResult::kOk;
}

void decode(const TPayload& payload, SLightStatus& message) noexcept {
    const std::uint64_t frame = loadIntel(payload);

    message.brakeLightsOn = getRaw(frame, kBrakeLightsOn) != 0U;
    message.lowBeamOn = getRaw(frame, kLowBeamOn) != 0U;
    message.brakeLightBulbFault = getRaw(frame, kBrakeLightBulbFault) != 0U;

    const std::uint64_t lightBitStatusRaw = getRaw(frame, kLightBitStatus);
    if (lightBitStatusRaw <= kLightBitStatusRawMax) {
        message.lightBitStatus = static_cast<ELightBitStatus>(lightBitStatusRaw);
    } else {
        message.lightBitStatus = std::nullopt;
    }
}

EEncodeResult encode(const SLightStatus& message, TPayload& payload) noexcept {
    if (!message.lightBitStatus.has_value()) {
        return EEncodeResult::kInvalidValue;
    }
    const std::uint64_t lightBitStatusRaw = static_cast<std::uint64_t>(*message.lightBitStatus);
    if (lightBitStatusRaw > kLightBitStatusRawMax) {
        return EEncodeResult::kInvalidValue;
    }

    std::uint64_t frame = loadIntel(payload) & kE2eBits;

    setRaw(frame, kBrakeLightsOn, static_cast<std::uint64_t>(message.brakeLightsOn));
    setRaw(frame, kLowBeamOn, static_cast<std::uint64_t>(message.lowBeamOn));
    setRaw(frame, kBrakeLightBulbFault, static_cast<std::uint64_t>(message.brakeLightBulbFault));
    setRaw(frame, kLightBitStatus, lightBitStatusRaw);

    storeIntel(frame, payload);
    return EEncodeResult::kOk;
}

void decode(const TPayload& payload, SLightCommand& message) noexcept {
    const std::uint64_t frame = loadIntel(payload);

    message.brakeLightsRequest = getRaw(frame, kBrakeLightsRequest) != 0U;
}

EEncodeResult encode(const SLightCommand& message, TPayload& payload) noexcept {
    std::uint64_t frame = loadIntel(payload) & kE2eBits;

    setRaw(frame, kBrakeLightsRequest, static_cast<std::uint64_t>(message.brakeLightsRequest));

    storeIntel(frame, payload);
    return EEncodeResult::kOk;
}

void decode(const TPayload& payload, SVehicleState& message) noexcept {
    const std::uint64_t frame = loadIntel(payload);

    message.vehicleState = static_cast<EVehicleState>(getRaw(frame, kVehicleState));
}

EEncodeResult encode(const SVehicleState& message, TPayload& payload) noexcept {
    const std::uint64_t vehicleStateRaw = static_cast<std::uint64_t>(message.vehicleState);
    if (vehicleStateRaw > kVehicleStateRawMax) {
        return EEncodeResult::kInvalidValue;
    }

    std::uint64_t frame = loadIntel(payload) & kE2eBits;

    setRaw(frame, kVehicleState, vehicleStateRaw);

    storeIntel(frame, payload);
    return EEncodeResult::kOk;
}

void decode(const TPayload& payload, SDashboardStatus& message) noexcept {
    const std::uint64_t frame = loadIntel(payload);

    message.amberLamp = getRaw(frame, kAmberLamp) != 0U;
    message.redLamp = getRaw(frame, kRedLamp) != 0U;
    message.alert = getRaw(frame, kAlert) != 0U;
    message.faultIndex = toPhysical(getRaw(frame, kFaultIndex), kFaultIndexScale, kFaultIndexOffset);
    message.faultDtc = toPhysical(getRaw(frame, kFaultDtc), kFaultDtcScale, kFaultDtcOffset);

    const std::uint64_t faultCountRaw = getRaw(frame, kFaultCount);
    if (faultCountRaw <= kFaultCountRawMax) {
        message.faultCount = toPhysical(faultCountRaw, kFaultCountScale, kFaultCountOffset);
    } else {
        message.faultCount = std::nullopt;
    }
}

EEncodeResult encode(const SDashboardStatus& message, TPayload& payload) noexcept {
    if (!message.faultCount.has_value()) {
        return EEncodeResult::kInvalidValue;
    }
    const float faultCount = *message.faultCount;
    const bool faultCountInRange = faultCount >= kFaultCountMin && faultCount <= kFaultCountMax;
    if (!faultCountInRange) {
        return EEncodeResult::kInvalidValue;
    }

    const float faultIndex = message.faultIndex;
    const bool faultIndexInRange = faultIndex >= kFaultIndexMin && faultIndex <= kFaultIndexMax;
    if (!faultIndexInRange) {
        return EEncodeResult::kInvalidValue;
    }

    const float faultDtc = message.faultDtc;
    const bool faultDtcInRange = faultDtc >= kFaultDtcMin && faultDtc <= kFaultDtcMax;
    if (!faultDtcInRange) {
        return EEncodeResult::kInvalidValue;
    }

    std::uint64_t frame = loadIntel(payload) & kE2eBits;

    setRaw(frame, kAmberLamp, static_cast<std::uint64_t>(message.amberLamp));
    setRaw(frame, kRedLamp, static_cast<std::uint64_t>(message.redLamp));
    setRaw(frame, kAlert, static_cast<std::uint64_t>(message.alert));
    setRaw(frame, kFaultCount, toRaw(faultCount, kFaultCountScale, kFaultCountOffset));
    setRaw(frame, kFaultIndex, toRaw(faultIndex, kFaultIndexScale, kFaultIndexOffset));
    setRaw(frame, kFaultDtc, toRaw(faultDtc, kFaultDtcScale, kFaultDtcOffset));

    storeIntel(frame, payload);
    return EEncodeResult::kOk;
}

}  // namespace cvc::comm
