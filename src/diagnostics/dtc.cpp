#include "diagnostics/dtc.hpp"

#include <cstddef>

namespace cvc::diagnostics {

namespace {

constexpr std::array<char, 4> kSystems{'P', 'C', 'B', 'U'};
constexpr std::array<char, 16> kHexDigits{'0', '1', '2', '3', '4', '5', '6', '7',
                                          '8', '9', 'A', 'B', 'C', 'D', 'E', 'F'};

[[nodiscard]]
int hexValue(char digit) noexcept {
    if (digit >= '0' && digit <= '9') {
        return digit - '0';
    }
    if (digit >= 'A' && digit <= 'F') {
        return digit - 'A' + 10;
    }
    return -1;
}

}  // namespace

void formatDtc(TDtcCode code, TDtcText& text) noexcept {
    text[0] = kSystems[(code >> 14U) & 0x3U];
    text[1] = kHexDigits[(code >> 12U) & 0x3U];
    text[2] = kHexDigits[(code >> 8U) & 0xFU];
    text[3] = kHexDigits[(code >> 4U) & 0xFU];
    text[4] = kHexDigits[code & 0xFU];
    text[5] = '\0';
}

bool parseDtc(const char* text, TDtcCode& code) noexcept {
    std::uint16_t systemBits = 0U;
    bool knownSystem = false;
    for (std::size_t i = 0U; i < kSystems.size(); ++i) {
        if (text[0] == kSystems[i]) {
            systemBits = static_cast<std::uint16_t>(i);
            knownSystem = true;
        }
    }
    if (!knownSystem) {
        return false;
    }
    std::uint16_t digits = 0U;
    for (std::size_t i = 1U; i <= 4U; ++i) {
        const int value = hexValue(text[i]);
        if (value < 0 || (i == 1U && value > 3)) {
            return false;
        }
        digits = static_cast<std::uint16_t>((digits << 4U) | static_cast<std::uint16_t>(value));
    }
    code = static_cast<TDtcCode>((systemBits << 14U) | digits);
    return true;
}

}  // namespace cvc::diagnostics
