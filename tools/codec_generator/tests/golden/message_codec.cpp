// Generated from tools/codec_generator/tests/brake_status.dbc. Do not edit by hand.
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

constexpr SSignalLayout kBrakePedalPressed{0U, 0x1U};
constexpr SSignalLayout kAbsActive{1U, 0x1U};
constexpr SSignalLayout kAbsFault{2U, 0x1U};
constexpr SSignalLayout kBrakePressure{8U, 0xFFFU};
constexpr float kBrakePressureScale = 0.1F;
constexpr float kBrakePressureOffset = 0.0F;
constexpr float kBrakePressureMin = 0.0F;
constexpr float kBrakePressureMax = 250.0F;
constexpr std::uint64_t kBrakePressureRawMax = 2500U;

}  // namespace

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

    std::uint64_t frame = loadIntel(payload) & kE2eBits;

    setRaw(frame, kBrakePedalPressed, static_cast<std::uint64_t>(message.brakePedalPressed));
    setRaw(frame, kAbsActive, static_cast<std::uint64_t>(message.absActive));
    setRaw(frame, kAbsFault, static_cast<std::uint64_t>(message.absFault));
    setRaw(frame, kBrakePressure, toRaw(brakePressureBar, kBrakePressureScale, kBrakePressureOffset));

    storeIntel(frame, payload);
    return EEncodeResult::kOk;
}

}  // namespace cvc::comm
