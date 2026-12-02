#pragma once

#include <array>
#include <cstddef>

namespace cvc::dashboard {

// A fixed-size text buffer that the views write into, so rendering never allocates (ADR 0005). Text
// that does not fit is cut and the buffer is marked truncated; the content is always null-terminated.
class CTextBuffer final {
public:
    static constexpr std::size_t kCapacity = 8192U;

    void clear() noexcept;

    // Appends text formatted as by std::printf.
    [[gnu::format(printf, 2, 3)]]
    void append(const char* format, ...) noexcept;

    // Appends text as a JSON string: in quotes, with quotes, backslashes and control characters escaped.
    void appendJsonString(const char* text) noexcept;

    [[nodiscard]]
    const char* data() const noexcept;
    [[nodiscard]]
    std::size_t size() const noexcept;
    [[nodiscard]]
    bool truncated() const noexcept;

private:
    void appendChar(char character) noexcept;

    std::array<char, kCapacity> text_{};
    std::size_t length_ = 0U;
    bool truncated_ = false;
};

}  // namespace cvc::dashboard
