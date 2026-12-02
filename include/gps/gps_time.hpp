#pragma once

#include <chrono>
#include <cstdint>

#include "core/clock.hpp"
#include "diagnostics/wall_clock.hpp"
#include "gps/gps_status.hpp"

namespace cvc::gps {

struct STimestamp {
    std::int64_t utcMs = 0;
    bool synchronised = false;  // Taken from GPS time; false when taken from the system clock (SYS_TIME_002).
};

// The time now: from the latest GPS fix while there is one, the fix's UTC plus the monotonic time since its
// sentence was read, synchronised; otherwise from the system clock, not synchronised.
// [SW_GPS_005]
[[nodiscard]]
inline STimestamp timestampNow(const SGpsStatus& gps, core::TTimePoint now,
                               const diagnostics::IWallClock& systemClock) noexcept {
    STimestamp timestamp;
    if (gps.fix.has_value()) {
        const auto sinceFix = std::chrono::duration_cast<std::chrono::milliseconds>(now - gps.receivedAt);
        timestamp.utcMs = gps.fix->utcMs + sinceFix.count();
        timestamp.synchronised = true;
    } else {
        timestamp.utcMs = systemClock.nowUtcMs();
    }
    return timestamp;
}

}  // namespace cvc::gps
