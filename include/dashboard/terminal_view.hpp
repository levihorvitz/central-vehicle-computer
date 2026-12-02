#pragma once

#include "core/clock.hpp"
#include "dashboard/dashboard_model.hpp"
#include "dashboard/text_buffer.hpp"

namespace cvc::dashboard {

// Writes the view of the model at time now as text for a terminal: the warning lamps, a table of the
// messages, and the active fault list. Terminal control codes are left to the caller.
// [SW_DSP_002] [SW_DSP_003]
void renderTerminal(const CDashboardModel& model, core::TTimePoint now, CTextBuffer& text) noexcept;

}  // namespace cvc::dashboard
