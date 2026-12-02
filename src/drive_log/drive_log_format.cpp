#include "drive_log/drive_log_format.hpp"

#include <cstdio>
#include <optional>

namespace cvc::drive_log {

namespace {

struct SCivil {
    int year;
    int month;
    int day;
};

// The date of a day count since 1970-01-01 (H. Hinnant, civil_from_days).
SCivil civilFromDays(std::int64_t days) noexcept {
    days += 719468;
    const std::int64_t era = (days >= 0 ? days : days - 146096) / 146097;
    const auto dayOfEra = static_cast<unsigned int>(days - era * 146097);
    const unsigned int yearOfEra = (dayOfEra - dayOfEra / 1460 + dayOfEra / 36524 - dayOfEra / 146096) / 365;
    const unsigned int dayOfYear = dayOfEra - (365 * yearOfEra + yearOfEra / 4 - yearOfEra / 100);
    const unsigned int shiftedMonth = (5 * dayOfYear + 2) / 153;
    const auto day = static_cast<int>(dayOfYear - (153 * shiftedMonth + 2) / 5 + 1);
    const auto month = static_cast<int>(shiftedMonth < 10 ? shiftedMonth + 3 : shiftedMonth - 9);
    const auto year = static_cast<int>(static_cast<std::int64_t>(yearOfEra) + era * 400 + (month <= 2 ? 1 : 0));
    return {year, month, day};
}

struct SUtcParts {
    SCivil date;
    int hour;
    int minute;
    int second;
    int millisecond;
};

SUtcParts split(std::int64_t utcMs) noexcept {
    constexpr std::int64_t kMsPerDay = 86400000;
    std::int64_t days = utcMs / kMsPerDay;
    std::int64_t msOfDay = utcMs % kMsPerDay;
    if (msOfDay < 0) {
        msOfDay += kMsPerDay;
        --days;
    }
    const auto ms = static_cast<int>(msOfDay);
    return {civilFromDays(days), ms / 3600000, ms / 60000 % 60, ms / 1000 % 60, ms % 1000};
}

[[nodiscard]]
std::size_t checked(int written, std::size_t capacity) noexcept {
    return written > 0 && static_cast<std::size_t>(written) < capacity ? static_cast<std::size_t>(written) : 0U;
}

// Appends ",value" with the given precision, or "," for an unknown value.
[[nodiscard]]
bool appendField(char* buffer, std::size_t capacity, std::size_t& length, const std::optional<double>& value,
                 int precision) noexcept {
    const int written = value.has_value()
                            ? std::snprintf(buffer + length, capacity - length, ",%.*f", precision, *value)
                            : std::snprintf(buffer + length, capacity - length, ",");
    const std::size_t added = checked(written, capacity - length);
    length += added;
    return added > 0U;
}

[[nodiscard]]
std::optional<double> widen(const std::optional<float>& value) noexcept {
    return value.has_value() ? std::optional<double>(static_cast<double>(*value)) : std::nullopt;
}

}  // namespace

std::size_t formatUtc(std::int64_t utcMs, char* buffer, std::size_t capacity) noexcept {
    const SUtcParts parts = split(utcMs);
    return checked(
        std::snprintf(buffer, capacity, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", parts.date.year, parts.date.month,
                      parts.date.day, parts.hour, parts.minute, parts.second, parts.millisecond),
        capacity);
}

std::size_t formatDriveName(std::int64_t startUtcMs, TFileName& name) noexcept {
    const SUtcParts parts = split(startUtcMs);
    return checked(std::snprintf(name.data(), name.size(), "drive_%04d%02d%02dT%02d%02d%02dZ", parts.date.year,
                                 parts.date.month, parts.date.day, parts.hour, parts.minute, parts.second),
                   name.size());
}

std::size_t formatSample(const SDriveSample& sample, TLine& line) noexcept {
    std::size_t length = formatUtc(sample.time.utcMs, line.data(), line.size());
    if (length == 0U) {
        return 0U;
    }
    const std::size_t flag =
        checked(std::snprintf(line.data() + length, line.size() - length, ",%d", sample.time.synchronised ? 1 : 0),
                line.size() - length);
    length += flag;
    const bool fix = sample.position.has_value();
    const bool ok =
        flag > 0U &&
        appendField(line.data(), line.size(), length,
                    fix ? std::optional<double>(sample.position->latitudeDeg) : std::nullopt, 6) &&
        appendField(line.data(), line.size(), length,
                    fix ? std::optional<double>(sample.position->longitudeDeg) : std::nullopt, 6) &&
        appendField(line.data(), line.size(), length,
                    fix ? std::optional<double>(static_cast<double>(sample.position->speedKmh)) : std::nullopt, 1) &&
        appendField(line.data(), line.size(), length, widen(sample.values.vehicleSpeedKmh), 0) &&
        appendField(line.data(), line.size(), length, widen(sample.values.engineSpeedRpm), 0) &&
        appendField(line.data(), line.size(), length, widen(sample.values.coolantTempDegC), 0) &&
        appendField(line.data(), line.size(), length, widen(sample.values.moduleVoltageV), 2) &&
        appendField(line.data(), line.size(), length,
                    sample.gear.has_value() ? std::optional<double>(*sample.gear) : std::nullopt, 0);
    if (!ok || length + 2U > line.size()) {
        return 0U;
    }
    line[length] = '\n';
    ++length;
    line[length] = '\0';
    return length;
}

std::size_t formatSummary(const SDriveSummary& summary, std::array<char, 512>& text) noexcept {
    std::array<char, 32> start{};
    std::array<char, 32> end{};
    if (formatUtc(summary.start.utcMs, start.data(), start.size()) == 0U ||
        formatUtc(summary.end.utcMs, end.data(), end.size()) == 0U) {
        return 0U;
    }
    const SSpeedDifference& speed = summary.speedDifference;
    return checked(
        std::snprintf(text.data(), text.size(),
                      "start=%s\nstart_synchronised=%d\nend=%s\nend_synchronised=%d\nsamples=%u\n"
                      "speed_difference_samples=%u\nspeed_difference_mean_kmh=%.2f\n"
                      "speed_difference_mean_abs_kmh=%.2f\nspeed_difference_max_abs_kmh=%.2f\n",
                      start.data(), summary.start.synchronised ? 1 : 0, end.data(), summary.end.synchronised ? 1 : 0,
                      static_cast<unsigned int>(summary.samples), static_cast<unsigned int>(speed.samples),
                      speed.meanKmh, speed.meanAbsKmh, speed.maxAbsKmh),
        text.size());
}

}  // namespace cvc::drive_log
