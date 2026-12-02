#pragma once

#include <array>
#include <cstdint>

namespace cvc::diagnostics {

// An OBD-II diagnostic trouble code in its 2-byte form (SAE J2012, SAE J1979): bits 15-14 the system
// (P, C, B, U), bits 13-12 the first digit (0-3), bits 11-0 the last three hex digits. 0 means no code.
using TDtcCode = std::uint16_t;

inline constexpr TDtcCode kNoDtc = 0U;

// The code from its letter and its four digits written as hex, e.g. makeDtc('P', 0x0217) is P0217.
[[nodiscard]]
constexpr TDtcCode makeDtc(char system, std::uint16_t digits) noexcept {
    std::uint16_t systemBits = 0U;
    switch (system) {
        case 'C':
            systemBits = 1U;
            break;
        case 'B':
            systemBits = 2U;
            break;
        case 'U':
            systemBits = 3U;
            break;
        default:
            break;
    }
    return static_cast<TDtcCode>((systemBits << 14U) | (digits & 0x3FFFU));
}

using TDtcText = std::array<char, 6>;  // "P0217" and its terminating null.

// Writes the code as text, e.g. "P0217".
void formatDtc(TDtcCode code, TDtcText& text) noexcept;

// Reads a code written as by formatDtc(); returns false if text is not one.
[[nodiscard]]
bool parseDtc(const char* text, TDtcCode& code) noexcept;

// One stored DTC (SW_DIAG_002). Times are UTC, in milliseconds since 1970-01-01.
struct SDtcRecord {
    TDtcCode code = kNoDtc;
    std::int64_t firstConfirmedUtcMs = 0;
    std::int64_t lastConfirmedUtcMs = 0;
    std::uint32_t occurrences = 0U;
};

}  // namespace cvc::diagnostics
