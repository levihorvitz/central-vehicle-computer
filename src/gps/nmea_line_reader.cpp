#include "gps/nmea_line_reader.hpp"

namespace cvc::gps {

bool CNmeaLineReader::push(char character, std::string_view& sentence) noexcept {
    if (character == '$') {
        buffer_[0] = character;
        length_ = 1U;
        inSentence_ = true;
        return false;
    }
    if (!inSentence_) {
        return false;
    }
    if (character == '\r' || character == '\n') {
        inSentence_ = false;
        sentence = std::string_view(buffer_.data(), length_);
        return true;
    }
    if (length_ == buffer_.size()) {
        inSentence_ = false;  // Too long: not NMEA, or a lost line end.
        return false;
    }
    buffer_[length_] = character;
    ++length_;
    return false;
}

}  // namespace cvc::gps
