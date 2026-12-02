#pragma once

#include <optional>

#include "core/clock.hpp"
#include "gps/nmea.hpp"

namespace cvc::gps {

// Published by the GPS receiver every cycle: the latest valid fix and when its sentence ended, or empty
// when there has been no valid fix within CGpsReceiver::kFixMaxAge.
// [SW_GPS_003]
struct SGpsStatus {
    std::optional<SGpsFix> fix{};
    core::TTimePoint receivedAt{};  // Monotonic time at which the fix's sentence was read.
};

}  // namespace cvc::gps
