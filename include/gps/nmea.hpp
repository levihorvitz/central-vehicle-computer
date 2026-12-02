#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace cvc::gps {

// A position fix from an RMC sentence (NMEA 0183): recommended minimum data, sent once a second by every
// GPS receiver.
struct SGpsFix {
    std::int64_t utcMs = 0;     // UTC, milliseconds since 1970-01-01.
    double latitudeDeg = 0.0;   // North positive.
    double longitudeDeg = 0.0;  // East positive.
    float speedKmh = 0.0F;      // Speed over ground.
};

// Whether the sentence, from '$' to the end of the line without CR LF, has a valid checksum: two hex digits
// after '*', the XOR of every character between '$' and '*'.
// [SW_GPS_001]
[[nodiscard]]
bool hasValidChecksum(std::string_view sentence) noexcept;

// The fix of an RMC sentence from any talker (GPRMC, GNRMC, ...) with a valid checksum and status A (valid);
// empty for any other sentence, a void fix (status V) or a field that cannot be read.
// [SW_GPS_001] [SW_GPS_002]
[[nodiscard]]
std::optional<SGpsFix> parseRmc(std::string_view sentence) noexcept;

}  // namespace cvc::gps
