#pragma once

#include <optional>

#include "comm/message_codec.hpp"
#include "dashboard/dashboard_model.hpp"
#include "diagnostics/dtc.hpp"

namespace cvc::dashboard {

// The words the terminal and the web dashboard both show, so the two views say the same thing.

[[nodiscard]]
const char* freshnessText(EFreshness freshness) noexcept;  // "no data", "ok" or "SILENT".

[[nodiscard]]
const char* engineStateText(const std::optional<comm::EEngineState>& state) noexcept;

[[nodiscard]]
const char* vehicleStateText(comm::EVehicleState state) noexcept;

// The short description of a DTC (SYS_DISP_004), or "Unknown fault" for a code without one.
[[nodiscard]]
const char* faultDescription(diagnostics::TDtcCode code) noexcept;

}  // namespace cvc::dashboard
