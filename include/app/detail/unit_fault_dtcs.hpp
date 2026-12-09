#pragma once

#include "diagnostics/unit_dtcs.hpp"

// The DTC of each fault of the health monitor and of each vehicle unit, by the fault's index in the unit's
// SUnitFaults (SW_DIAG_001). The codes themselves are in app/dtc_assignments.hpp. Used by
// app::CCentralVehicleComputer only.
namespace cvc::app::detail {

[[nodiscard]]
diagnostics::SUnitDtcs healthDtcs() noexcept;

[[nodiscard]]
diagnostics::SUnitDtcs engineDtcs() noexcept;

[[nodiscard]]
diagnostics::SUnitDtcs brakesDtcs() noexcept;

[[nodiscard]]
diagnostics::SUnitDtcs batteryDtcs() noexcept;

[[nodiscard]]
diagnostics::SUnitDtcs doorsDtcs() noexcept;

[[nodiscard]]
diagnostics::SUnitDtcs lightingDtcs() noexcept;

[[nodiscard]]
diagnostics::SUnitDtcs airConditioningDtcs() noexcept;

}  // namespace cvc::app::detail
