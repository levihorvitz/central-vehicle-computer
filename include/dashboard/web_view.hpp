#pragma once

#include "core/clock.hpp"
#include "dashboard/dashboard_model.hpp"
#include "dashboard/text_buffer.hpp"

namespace cvc::dashboard {

// Writes the view of the model at time now as one JSON object, the data of one Server-Sent Event for
// the web page (ADR 0015). Keys: "central" (freshness of DASHBOARD_STATUS), "amber", "red", "alert",
// "state" and "stateFresh", "engine", "brakes" (with the speed), "battery", "lights", and "faults", a list of {"dtc",
// "text"} with null for an entry not received yet. [SW_DSP_002] [SW_DSP_003] [SW_DSP_004]
void renderJson(const CDashboardModel& model, core::TTimePoint now, CTextBuffer& text) noexcept;

}  // namespace cvc::dashboard
