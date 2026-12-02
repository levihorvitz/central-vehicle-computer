#include "dashboard/text_buffer.hpp"

#include <cstdarg>
#include <cstdio>

namespace cvc::dashboard {

void CTextBuffer::clear() noexcept {
    length_ = 0U;
    truncated_ = false;
    text_[0] = '\0';
}

// A printf-style function, so that the compiler checks each format against its arguments (gnu::format);
// a parameter pack would lose that check. va_list is an array type on x86-64, hence the decay.
// NOLINTBEGIN(cert-dcl50-cpp, cppcoreguidelines-pro-bounds-array-to-pointer-decay)
void CTextBuffer::append(const char* format, ...) noexcept {
    const std::size_t available = text_.size() - length_;  // At least 1: the terminating null.
    std::va_list arguments;
    va_start(arguments, format);
    const int written = std::vsnprintf(&text_[length_], available, format, arguments);
    va_end(arguments);
    // NOLINTEND(cert-dcl50-cpp, cppcoreguidelines-pro-bounds-array-to-pointer-decay)
    if (written < 0) {
        text_[length_] = '\0';
        truncated_ = true;
        return;
    }
    const auto length = static_cast<std::size_t>(written);
    if (length >= available) {
        length_ = text_.size() - 1U;
        truncated_ = true;
        return;
    }
    length_ += length;
}

void CTextBuffer::appendJsonString(const char* text) noexcept {
    appendChar('"');
    for (const char* next = text; *next != '\0'; ++next) {
        const char character = *next;
        if (character == '"' || character == '\\') {
            appendChar('\\');
            appendChar(character);
        } else if (static_cast<unsigned char>(character) < 0x20U) {
            append("\\u%04x", static_cast<unsigned int>(static_cast<unsigned char>(character)));
        } else {
            appendChar(character);
        }
    }
    appendChar('"');
}

void CTextBuffer::appendChar(char character) noexcept {
    if (length_ + 1U >= text_.size()) {
        truncated_ = true;
        return;
    }
    text_[length_] = character;
    ++length_;
    text_[length_] = '\0';
}

const char* CTextBuffer::data() const noexcept {
    return text_.data();
}

std::size_t CTextBuffer::size() const noexcept {
    return length_;
}

bool CTextBuffer::truncated() const noexcept {
    return truncated_;
}

}  // namespace cvc::dashboard
