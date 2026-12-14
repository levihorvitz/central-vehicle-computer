#include "diagnostics/checksummed_text.hpp"

#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstring>

namespace cvc::diagnostics {

namespace {

constexpr const char* kEndMarker = "END ";
constexpr std::size_t kEndMarkerLength = 4U;
constexpr std::size_t kCrcHexDigits = 8U;
constexpr std::size_t kEndLineLength = kEndMarkerLength + kCrcHexDigits + 1U;  // With the newline.

}  // namespace

std::uint32_t crc32(const char* data, std::size_t length) noexcept {
    std::uint32_t crc = 0xFFFFFFFFU;
    for (std::size_t i = 0U; i < length; ++i) {
        crc ^= static_cast<std::uint8_t>(data[i]);
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 1U) != 0U ? (crc >> 1U) ^ 0xEDB88320U : crc >> 1U;
        }
    }
    return crc ^ 0xFFFFFFFFU;
}

std::size_t appendEndLine(char* buffer, std::size_t length, std::size_t capacity) noexcept {
    if (length >= capacity) {
        return 0U;
    }
    const std::uint32_t crc = crc32(buffer, length);
    const int written = std::snprintf(buffer + length, capacity - length, "%s%08" PRIx32 "\n", kEndMarker, crc);
    if (written < 0 || static_cast<std::size_t>(written) >= capacity - length) {
        return 0U;
    }
    return length + static_cast<std::size_t>(written);
}

bool verifyEndLine(const char* text, std::size_t length, std::size_t& contentLength) noexcept {
    if (length < kEndLineLength) {
        return false;
    }
    const std::size_t content = length - kEndLineLength;
    const char* const endLine = text + content;
    if (std::memcmp(endLine, kEndMarker, kEndMarkerLength) != 0 || text[length - 1U] != '\n') {
        return false;
    }
    std::uint32_t storedCrc = 0U;
    for (std::size_t i = 0U; i < kCrcHexDigits; ++i) {
        const char digit = endLine[kEndMarkerLength + i];
        std::uint32_t value = 0U;
        if (digit >= '0' && digit <= '9') {
            value = static_cast<std::uint32_t>(digit - '0');
        } else if (digit >= 'a' && digit <= 'f') {
            value = static_cast<std::uint32_t>(digit - 'a' + 10);
        } else {
            return false;
        }
        storedCrc = (storedCrc << 4U) | value;
    }
    if (crc32(text, content) != storedCrc) {
        return false;
    }
    contentLength = content;
    return true;
}

EReadResult readSmallFile(const char* path, char* buffer, std::size_t capacity, std::size_t& length) noexcept {
    const int fd = ::open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return errno == ENOENT ? EReadResult::kNoFile : EReadResult::kFailed;
    }
    std::size_t total = 0U;
    bool readError = false;
    bool tooLarge = false;
    while (true) {
        char* const target = total < capacity ? buffer + total : nullptr;
        char overflow = '\0';  // A byte past the capacity means the file is too large.
        const std::size_t room = total < capacity ? capacity - total : 1U;
        const ssize_t got = ::read(fd, target != nullptr ? target : &overflow, room);
        if (got < 0) {
            if (errno == EINTR) {
                continue;
            }
            readError = true;
            break;
        }
        if (got == 0) {
            break;
        }
        if (target == nullptr) {
            tooLarge = true;
            break;
        }
        total += static_cast<std::size_t>(got);
    }
    ::close(fd);
    if (readError || tooLarge) {
        return EReadResult::kFailed;
    }
    length = total;
    return EReadResult::kRead;
}

}  // namespace cvc::diagnostics
