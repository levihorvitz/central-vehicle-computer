#include "dashboard/view_text.hpp"

#include "app/dtc_assignments.hpp"

namespace cvc::dashboard {

const char* freshnessText(EFreshness freshness) noexcept {
    switch (freshness) {
        case EFreshness::kNoData:
            return "no data";
        case EFreshness::kOk:
            return "ok";
        case EFreshness::kSilent:
            return "SILENT";
    }
    return "?";
}

const char* engineStateText(const std::optional<comm::EEngineState>& state) noexcept {
    if (!state.has_value()) {
        return "invalid";
    }
    switch (*state) {
        case comm::EEngineState::kOff:
            return "off";
        case comm::EEngineState::kRunning:
            return "running";
        case comm::EEngineState::kFault:
            return "FAULT";
    }
    return "invalid";
}

const char* vehicleStateText(comm::EVehicleState state) noexcept {
    switch (state) {
        case comm::EVehicleState::kStarting:
            return "Starting";
        case comm::EVehicleState::kNormal:
            return "Normal";
        case comm::EVehicleState::kLimited:
            return "LIMITED";
        case comm::EVehicleState::kSafe:
            return "SAFE";
    }
    return "?";
}

// The dashboard unit has the same DTC table as the central computer, as a real dashboard would.
const char* faultDescription(diagnostics::TDtcCode code) noexcept {
    const char* const text = app::dtc::describe(code);
    return text != nullptr ? text : "Unknown fault";
}

}  // namespace cvc::dashboard
