#pragma once

#include <chrono>

#include "core/clock.hpp"

namespace cvc::app {

constexpr core::TDuration kCyclePeriod = std::chrono::milliseconds(20);       // SW_SCHED_001
constexpr core::TDuration kUnitSilenceTime = std::chrono::milliseconds(70);  // SW_MGR_005

}  // namespace cvc::app
