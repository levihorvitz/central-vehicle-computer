#pragma once

#include <chrono>

#include "core/clock.hpp"

namespace cvc::app {

constexpr core::TDuration kCyclePeriod = std::chrono::milliseconds(20);       // SW_SCHED_001
constexpr core::TDuration kUnitSilenceTime = std::chrono::milliseconds(70);   // SW_MGR_005
constexpr core::TDuration kFaultConfirmTime = std::chrono::milliseconds(60);  // SW_FLT_002
constexpr core::TDuration kFaultClearTime = std::chrono::seconds(1);          // SW_FLT_003

}  // namespace cvc::app
