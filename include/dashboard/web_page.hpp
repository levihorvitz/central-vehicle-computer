#pragma once

#include <string_view>

namespace cvc::dashboard {

// The web dashboard page: HTML, CSS and JavaScript in one document, served at "/". It opens the event
// stream at "/events" and shows each event (renderJson()); it needs no software on the phone (SYS_DISP_005)
// and no input from the driver (SYS_SAFE_003).
// [SW_DSP_004] [SW_DSP_007]
[[nodiscard]]
std::string_view webPage() noexcept;

}  // namespace cvc::dashboard
