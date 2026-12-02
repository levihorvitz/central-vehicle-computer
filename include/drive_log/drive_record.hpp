#pragma once

#include <cstdint>
#include <optional>

#include "gps/gps_time.hpp"
#include "gps/nmea.hpp"
#include "vehicle/vehicle_values.hpp"

namespace cvc::drive_log {

// One sample of a drive (SYS_VEH_004, SYS_LOC_001).
struct SDriveSample {
    gps::STimestamp time{};
    std::optional<gps::SGpsFix> position{};
    vehicle::SVehicleValues values{};
    std::optional<std::uint8_t> gear{};
};

// GPS speed minus vehicle speed over a drive (SYS_LOC_002).
struct SSpeedDifference {
    std::uint32_t samples = 0U;
    double meanKmh = 0.0;  // Mean of GPS minus vehicle: the vehicle's speedometer error, with its sign.
    double meanAbsKmh = 0.0;
    double maxAbsKmh = 0.0;
};

struct SDriveSummary {
    gps::STimestamp start{};
    gps::STimestamp end{};
    std::uint32_t samples = 0U;
    SSpeedDifference speedDifference{};
};

// What the drive logger hands to the writer: the start of a drive, a sample, or its end with the summary.
struct SDriveRecord {
    enum class EKind : std::uint8_t {
        kStart,
        kSample,
        kEnd,
    };

    EKind kind = EKind::kSample;
    SDriveSample sample{};    // For kSample.
    SDriveSummary summary{};  // For kStart (start only) and kEnd.
};

}  // namespace cvc::drive_log
