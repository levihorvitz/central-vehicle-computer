#pragma once

#include <array>
#include <cstddef>
#include <string_view>

namespace cvc::gps {

// Assembles NMEA sentences from the bytes of a serial stream: from '$' to the end of the line, without CR LF.
// A sentence longer than the buffer is dropped, and reading starts again at the next '$'.
class CNmeaLineReader final {
public:
    static constexpr std::size_t kMaxSentence = 96U;  // NMEA 0183 allows 82 characters.

    // Takes one byte; returns true and sets sentence when it ends a sentence. The view is valid until the
    // next call.
    // [SW_GPS_001]
    [[nodiscard]]
    bool push(char character, std::string_view& sentence) noexcept;

private:
    std::array<char, kMaxSentence> buffer_{};
    std::size_t length_ = 0U;
    bool inSentence_ = false;
};

}  // namespace cvc::gps
