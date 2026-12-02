#pragma once

#include <cstdint>
#include <optional>

namespace cvc::shared_buffer {

// The engine state as the other managers see it. Unlike the EngineState signal in the ICD, it can be
// unknown: no message accepted since init, the engine unit silent, or a value the ICD does not allow.
enum class EEngineState : std::uint8_t {
    kUnknown,
    kOff,
    kRunning,
    kFault,
};

// Published by the engine manager every cycle. A status, not an event (ADR 0003). An empty value is
// unknown, for the same reasons as EEngineState::kUnknown.
// [SW_ENG_001]
struct SEngineUnitStatus {
    EEngineState state = EEngineState::kUnknown;
    std::optional<float> engineSpeedRpm{};
    std::optional<float> coolantTempDegC{};
    bool unitSilent = false;
};

}  // namespace cvc::shared_buffer
