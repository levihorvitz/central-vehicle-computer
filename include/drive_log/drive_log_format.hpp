#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "drive_log/drive_record.hpp"

namespace cvc::drive_log {

// The text of the drive log files, written into fixed buffers (ADR 0005). Every function returns the length
// written, or 0 if it does not fit.

using TLine = std::array<char, 256>;
using TFileName = std::array<char, 64>;

// The header line of a drive's CSV file, with its line end.
inline constexpr std::string_view kCsvHeader =
    "utc,synchronised,latitude_deg,longitude_deg,gps_speed_kmh,vehicle_speed_kmh,engine_speed_rpm,"
    "coolant_temp_degc,module_voltage_v,gear\n";

// ISO 8601 UTC with milliseconds: 2026-12-02T14:05:09.123Z.
// [SW_LOG_002]
std::size_t formatUtc(std::int64_t utcMs, char* buffer, std::size_t capacity) noexcept;

// drive_20261202T140509Z: the start of the drive, for the names of its files.
// [SW_LOG_003]
std::size_t formatDriveName(std::int64_t startUtcMs, TFileName& name) noexcept;

// One CSV line of a sample, with its line end; an unknown value is an empty field.
// [SW_LOG_002]
std::size_t formatSample(const SDriveSample& sample, TLine& line) noexcept;

// The summary file: key=value lines with the start, the end, the sample count and the speed comparison.
// [SW_LOG_001] [SW_LOG_004]
std::size_t formatSummary(const SDriveSummary& summary, std::array<char, 512>& text) noexcept;

}  // namespace cvc::drive_log
