#include "gps/nmea.hpp"

#include <array>
#include <cmath>
#include <cstddef>

namespace cvc::gps {

namespace {

constexpr double kKmhPerKnot = 1.852;
constexpr std::size_t kRmcFields = 10U;  // Up to and including the date; later fields are not used.

[[nodiscard]]
std::optional<unsigned int> hexDigit(char character) noexcept {
    if (character >= '0' && character <= '9') {
        return static_cast<unsigned int>(character - '0');
    }
    if (character >= 'A' && character <= 'F') {
        return static_cast<unsigned int>(character - 'A' + 10);
    }
    if (character >= 'a' && character <= 'f') {
        return static_cast<unsigned int>(character - 'a' + 10);
    }
    return std::nullopt;
}

// A decimal number with an optional fraction, such as 4916.45 or 022.4; no sign, no exponent. Parsed here
// rather than with strtod, which depends on the locale.
[[nodiscard]]
std::optional<double> parseDecimal(std::string_view text) noexcept {
    if (text.empty()) {
        return std::nullopt;
    }
    double value = 0.0;
    double scale = 1.0;
    bool fraction = false;
    bool digits = false;
    for (const char character : text) {
        if (character == '.' && !fraction) {
            fraction = true;
        } else if (character >= '0' && character <= '9') {
            digits = true;
            if (fraction) {
                scale /= 10.0;
                value += (character - '0') * scale;
            } else {
                value = value * 10.0 + (character - '0');
            }
        } else {
            return std::nullopt;
        }
    }
    return digits ? std::optional<double>(value) : std::nullopt;
}

[[nodiscard]]
std::optional<int> parseTwoDigits(std::string_view text, std::size_t at) noexcept {
    if (text.size() < at + 2U || text[at] < '0' || text[at] > '9' || text[at + 1U] < '0' || text[at + 1U] > '9') {
        return std::nullopt;
    }
    return (text[at] - '0') * 10 + (text[at + 1U] - '0');
}

// ddmm.mmmm (latitude, 2 degree digits) or dddmm.mmmm (longitude, 3) with N/S or E/W.
[[nodiscard]]
std::optional<double> parseCoordinate(std::string_view text, std::string_view hemisphere, std::size_t degreeDigits,
                                      char negative, char positive) noexcept {
    if (text.size() < degreeDigits + 2U || hemisphere.size() != 1U) {
        return std::nullopt;
    }
    const std::optional<double> degrees = parseDecimal(text.substr(0U, degreeDigits));
    const std::optional<double> minutes = parseDecimal(text.substr(degreeDigits));
    if (!degrees.has_value() || !minutes.has_value() || *minutes >= 60.0) {
        return std::nullopt;
    }
    const double value = *degrees + *minutes / 60.0;
    if (hemisphere[0] == positive) {
        return value;
    }
    if (hemisphere[0] == negative) {
        return -value;
    }
    return std::nullopt;
}

// Days since 1970-01-01 of a date in the proleptic Gregorian calendar (H. Hinnant, days_from_civil).
[[nodiscard]]
std::int64_t daysFromCivil(int year, int month, int day) noexcept {
    const int shiftedYear = month <= 2 ? year - 1 : year;
    const int era = (shiftedYear >= 0 ? shiftedYear : shiftedYear - 399) / 400;
    const int yearOfEra = shiftedYear - era * 400;
    const int dayOfYear = (153 * (month + (month > 2 ? -3 : 9)) + 2) / 5 + day - 1;
    const int dayOfEra = yearOfEra * 365 + yearOfEra / 4 - yearOfEra / 100 + dayOfYear;
    return static_cast<std::int64_t>(era) * 146097 + dayOfEra - 719468;
}

// hhmmss[.sss] and ddmmyy; years 00-79 are 2000-2079 and 80-99 are 1980-1999 (GPS started in 1980).
[[nodiscard]]
std::optional<std::int64_t> parseUtcMs(std::string_view time, std::string_view date) noexcept {
    const std::optional<int> hours = parseTwoDigits(time, 0U);
    const std::optional<int> minutes = parseTwoDigits(time, 2U);
    const std::optional<double> seconds = parseDecimal(time.substr(time.size() >= 4U ? 4U : time.size()));
    const std::optional<int> day = parseTwoDigits(date, 0U);
    const std::optional<int> month = parseTwoDigits(date, 2U);
    const std::optional<int> year = parseTwoDigits(date, 4U);
    if (!hours || !minutes || !seconds || !day || !month || !year || date.size() != 6U || *hours > 23 ||
        *minutes > 59 || *seconds >= 61.0 || *month < 1 || *month > 12 || *day < 1 || *day > 31) {
        return std::nullopt;
    }
    const int fullYear = *year < 80 ? 2000 + *year : 1900 + *year;
    const std::int64_t days = daysFromCivil(fullYear, *month, *day);
    const std::int64_t secondsMs = std::llround(*seconds * 1000.0);
    return ((days * 24 + *hours) * 60 + *minutes) * 60000 + secondsMs;
}

}  // namespace

bool hasValidChecksum(std::string_view sentence) noexcept {
    const std::size_t star = sentence.rfind('*');
    if (sentence.size() < 4U || sentence[0] != '$' || star == std::string_view::npos || star + 3U != sentence.size()) {
        return false;
    }
    unsigned int checksum = 0U;
    for (std::size_t i = 1U; i < star; ++i) {
        checksum ^= static_cast<unsigned char>(sentence[i]);
    }
    const std::optional<unsigned int> high = hexDigit(sentence[star + 1U]);
    const std::optional<unsigned int> low = hexDigit(sentence[star + 2U]);
    return high.has_value() && low.has_value() && ((*high << 4U) | *low) == checksum;
}

std::optional<SGpsFix> parseRmc(std::string_view sentence) noexcept {
    if (!hasValidChecksum(sentence)) {
        return std::nullopt;
    }
    const std::string_view body = sentence.substr(1U, sentence.rfind('*') - 1U);
    std::array<std::string_view, kRmcFields> fields{};
    std::size_t count = 0U;
    std::size_t start = 0U;
    while (count < kRmcFields) {
        const std::size_t comma = body.find(',', start);
        fields[count] = body.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
        ++count;
        if (comma == std::string_view::npos) {
            break;
        }
        start = comma + 1U;
    }
    // fields: 0 talker+RMC, 1 time, 2 status, 3-4 latitude, 5-6 longitude, 7 speed (knots), 8 course, 9 date.
    if (count < kRmcFields || fields[0].size() != 5U || fields[0].substr(2U) != "RMC" || fields[2] != "A") {
        return std::nullopt;
    }
    const std::optional<std::int64_t> utcMs = parseUtcMs(fields[1], fields[9]);
    const std::optional<double> latitude = parseCoordinate(fields[3], fields[4], 2U, 'S', 'N');
    const std::optional<double> longitude = parseCoordinate(fields[5], fields[6], 3U, 'W', 'E');
    const std::optional<double> knots = fields[7].empty() ? std::optional<double>(0.0) : parseDecimal(fields[7]);
    if (!utcMs || !latitude || !longitude || !knots || *latitude > 90.0 || *latitude < -90.0 || *longitude > 180.0 ||
        *longitude < -180.0) {
        return std::nullopt;
    }
    SGpsFix fix;
    fix.utcMs = *utcMs;
    fix.latitudeDeg = *latitude;
    fix.longitudeDeg = *longitude;
    fix.speedKmh = static_cast<float>(*knots * kKmhPerKnot);
    return fix;
}

}  // namespace cvc::gps
