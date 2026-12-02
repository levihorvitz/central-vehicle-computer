#pragma once

#include <chrono>

#include "core/clock.hpp"

namespace cvc::app {

constexpr core::TDuration kCyclePeriod = std::chrono::milliseconds(20);       // SW_SCHED_001
constexpr core::TDuration kUnitSilenceTime = std::chrono::milliseconds(70);   // SW_MGR_005
constexpr core::TDuration kUnitStartupTime = std::chrono::seconds(1);         // SW_MGR_005
constexpr core::TDuration kFaultConfirmTime = std::chrono::milliseconds(60);  // SW_FLT_002
constexpr core::TDuration kFaultClearTime = std::chrono::seconds(1);          // SW_FLT_003

// A unit missing at start-up is silent kUnitStartupTime after init and its silence fault is active
// kFaultConfirmTime later; the vehicle state manager sees a fault of a manager that runs after it one
// cycle later still (SW_VSM_002).
constexpr core::TDuration kVehicleStartupTime = kUnitStartupTime + kFaultConfirmTime + kCyclePeriod;

}  // namespace cvc::app
