#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

namespace cvc::vehicle {

// OBD-II service 01 (show current data) on the real vehicle (SAE J1979, ISO 15765-4).
inline constexpr std::uint8_t kServiceCurrentData = 0x01U;
inline constexpr std::uint8_t kServiceStoredDtcs = 0x03U;
inline constexpr std::uint8_t kPositiveResponseOffset = 0x40U;

// The values read from the vehicle (SYS_VEH_001), with the PID of each.
enum class EObdValue : std::uint8_t {
    kVehicleSpeed,   // PID 0D: A km/h.
    kEngineSpeed,    // PID 0C: (256 A + B) / 4 rpm.
    kCoolantTemp,    // PID 05: A - 40 degC.
    kModuleVoltage,  // PID 42: (256 A + B) / 1000 V.
};

inline constexpr std::size_t kObdValueCount = 4U;

struct SPidInfo {
    std::uint8_t pid;
    std::size_t dataBytes;  // Bytes after 41 <PID> in the response.
};

inline constexpr std::array<SPidInfo, kObdValueCount> kPids{{
    {0x0DU, 1U},
    {0x0CU, 2U},
    {0x05U, 1U},
    {0x42U, 2U},
}};

[[nodiscard]]
constexpr SPidInfo pidInfo(EObdValue value) noexcept {
    return kPids[static_cast<std::size_t>(value)];
}

// The physical value of the data bytes of a service 01 response for this PID.
[[nodiscard]]
inline float decodePid(EObdValue value, const std::uint8_t* data) noexcept {
    const auto word = static_cast<unsigned int>((data[0] << 8U) | (pidInfo(value).dataBytes == 2U ? data[1] : 0U));
    switch (value) {
        case EObdValue::kVehicleSpeed:
            return static_cast<float>(data[0]);
        case EObdValue::kEngineSpeed:
            return static_cast<float>(word) / 4.0F;
        case EObdValue::kCoolantTemp:
            return static_cast<float>(data[0]) - 40.0F;
        case EObdValue::kModuleVoltage:
            return static_cast<float>(word) / 1000.0F;
    }
    return 0.0F;
}

// The data bytes for a physical value, rounded and clamped to the range of the PID; for the simulated ECU.
// Returns the number of bytes written to data.
inline std::size_t encodePid(EObdValue value, float physical, std::uint8_t* data) noexcept {
    const auto clamp = [](float raw, float max) noexcept {
        return static_cast<unsigned int>(raw < 0.0F ? 0.0F : (raw > max ? max : raw) + 0.5F);
    };
    unsigned int raw = 0U;
    switch (value) {
        case EObdValue::kVehicleSpeed:
            raw = clamp(physical, 255.0F);
            break;
        case EObdValue::kEngineSpeed:
            raw = clamp(physical * 4.0F, 65535.0F);
            break;
        case EObdValue::kCoolantTemp:
            raw = clamp(physical + 40.0F, 255.0F);
            break;
        case EObdValue::kModuleVoltage:
            raw = clamp(physical * 1000.0F, 65535.0F);
            break;
    }
    if (pidInfo(value).dataBytes == 2U) {
        data[0] = static_cast<std::uint8_t>(raw >> 8U);
        data[1] = static_cast<std::uint8_t>(raw & 0xFFU);
        return 2U;
    }
    data[0] = static_cast<std::uint8_t>(raw);
    return 1U;
}

// The value for a PID, or empty for a PID not read here.
[[nodiscard]]
inline std::optional<EObdValue> valueOfPid(std::uint8_t pid) noexcept {
    for (std::size_t i = 0U; i < kObdValueCount; ++i) {
        if (kPids[i].pid == pid) {
            return static_cast<EObdValue>(i);
        }
    }
    return std::nullopt;
}

}  // namespace cvc::vehicle
