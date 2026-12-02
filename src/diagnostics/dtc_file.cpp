#include "diagnostics/dtc_file.hpp"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <cerrno>
#include <cinttypes>
#include <cstdio>
#include <cstring>

namespace cvc::diagnostics {

namespace {

constexpr const char* kHeader = "CVC-DTC 1\n";
constexpr const char* kEndMarker = "END ";
constexpr std::size_t kCrcHexDigits = 8U;

[[nodiscard]]
bool copyPath(const char* source, const char* suffix, std::array<char, 256>& target) noexcept {
    const int written = std::snprintf(target.data(), target.size(), "%s%s", source, suffix);
    return written > 0 && static_cast<std::size_t>(written) < target.size();
}

[[nodiscard]]
bool writeAll(int fd, const char* data, std::size_t length) noexcept {
    std::size_t done = 0U;
    while (done < length) {
        const ssize_t written = ::write(fd, data + done, length - done);
        if (written < 0) {
            if (errno == EINTR) {
                continue;
            }
            return false;
        }
        done += static_cast<std::size_t>(written);
    }
    return true;
}

// Reads a decimal number at text; advances text past it. Returns false if there is none.
template <typename TNumber>
[[nodiscard]]
bool readNumber(const char*& text, const char* end, TNumber& value) noexcept {
    bool negative = false;
    if (text < end && *text == '-') {
        negative = true;
        ++text;
    }
    const char* const start = text;
    TNumber result = 0;
    while (text < end && *text >= '0' && *text <= '9') {
        result = static_cast<TNumber>(result * 10 + (*text - '0'));
        ++text;
    }
    value = negative ? static_cast<TNumber>(-result) : result;
    return text != start;
}

[[nodiscard]]
bool expect(const char*& text, const char* end, char character) noexcept {
    if (text >= end || *text != character) {
        return false;
    }
    ++text;
    return true;
}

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

CDtcFile::CDtcFile(const char* path) noexcept {
    if (!copyPath(path, "", path_) || !copyPath(path, ".tmp", tempPath_) || !copyPath(path, "", directory_)) {
        path_[0] = '\0';
        return;
    }
    char* const lastSlash = std::strrchr(directory_.data(), '/');
    if (lastSlash == nullptr) {
        directory_[0] = '.';
        directory_[1] = '\0';
    } else if (lastSlash == directory_.data()) {
        directory_[1] = '\0';  // The file is in the root directory.
    } else {
        *lastSlash = '\0';
    }
}

bool CDtcFile::isValid() const noexcept {
    return path_[0] != '\0';
}

std::size_t CDtcFile::format(const SDtcSnapshot& snapshot, char* buffer, std::size_t capacity) noexcept {
    std::size_t length = 0U;
    const auto append = [&](int written) noexcept {
        if (written < 0 || static_cast<std::size_t>(written) >= capacity - length) {
            return false;
        }
        length += static_cast<std::size_t>(written);
        return true;
    };

    if (!append(std::snprintf(buffer, capacity, "%s", kHeader))) {
        return 0U;
    }
    for (std::size_t i = 0U; i < snapshot.count; ++i) {
        const SDtcRecord& record = snapshot.records[i];
        TDtcText code{};
        formatDtc(record.code, code);
        if (!append(std::snprintf(buffer + length, capacity - length, "%s %" PRId64 " %" PRId64 " %" PRIu32 "\n",
                                  code.data(), record.firstConfirmedUtcMs, record.lastConfirmedUtcMs,
                                  record.occurrences))) {
            return 0U;
        }
    }
    const std::uint32_t crc = crc32(buffer, length);
    if (!append(std::snprintf(buffer + length, capacity - length, "%s%08" PRIx32 "\n", kEndMarker, crc))) {
        return 0U;
    }
    return length;
}

bool CDtcFile::parse(const char* text, std::size_t length, SDtcSnapshot& snapshot) noexcept {
    const std::size_t headerLength = std::strlen(kHeader);
    if (length < headerLength || std::memcmp(text, kHeader, headerLength) != 0) {
        return false;
    }

    // The last line is "END <crc>\n"; the CRC covers everything before it.
    const std::size_t endLineLength = std::strlen(kEndMarker) + kCrcHexDigits + 1U;
    if (length < headerLength + endLineLength) {
        return false;
    }
    const std::size_t contentLength = length - endLineLength;
    const char* const endLine = text + contentLength;
    if (std::memcmp(endLine, kEndMarker, std::strlen(kEndMarker)) != 0 || text[length - 1U] != '\n') {
        return false;
    }
    std::uint32_t storedCrc = 0U;
    for (std::size_t i = 0U; i < kCrcHexDigits; ++i) {
        const char digit = endLine[std::strlen(kEndMarker) + i];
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
    if (crc32(text, contentLength) != storedCrc) {
        return false;
    }

    SDtcSnapshot result;
    const char* cursor = text + headerLength;
    while (cursor < endLine) {
        if (result.count == SDtcSnapshot::kCapacity) {
            return false;
        }
        SDtcRecord record;
        std::array<char, 6> code{};
        for (std::size_t i = 0U; i < 5U; ++i) {
            if (cursor >= endLine) {
                return false;
            }
            code[i] = *cursor;
            ++cursor;
        }
        if (!parseDtc(code.data(), record.code) || !expect(cursor, endLine, ' ') ||
            !readNumber(cursor, endLine, record.firstConfirmedUtcMs) || !expect(cursor, endLine, ' ') ||
            !readNumber(cursor, endLine, record.lastConfirmedUtcMs) || !expect(cursor, endLine, ' ') ||
            !readNumber(cursor, endLine, record.occurrences) || !expect(cursor, endLine, '\n')) {
            return false;
        }
        result.records[result.count] = record;
        ++result.count;
    }
    snapshot = result;
    return true;
}

bool CDtcFile::save(const SDtcSnapshot& snapshot) const noexcept {
    if (!isValid()) {
        return false;
    }
    std::array<char, kMaxFileSize> text{};
    const std::size_t length = format(snapshot, text.data(), text.size());
    if (length == 0U) {
        return false;
    }

    const int fd = ::open(tempPath_.data(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644);
    if (fd < 0) {
        return false;
    }
    const bool written = writeAll(fd, text.data(), length) && ::fsync(fd) == 0;
    if (::close(fd) != 0 || !written) {
        return false;
    }
    if (::rename(tempPath_.data(), path_.data()) != 0) {
        return false;
    }
    // The rename itself is durable only once the directory is synced.
    const int directoryFd = ::open(directory_.data(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directoryFd < 0) {
        return false;
    }
    const bool synced = ::fsync(directoryFd) == 0;
    return ::close(directoryFd) == 0 && synced;
}

ELoadResult CDtcFile::load(SDtcSnapshot& snapshot) const noexcept {
    if (!isValid()) {
        return ELoadResult::kCorrupted;
    }
    const int fd = ::open(path_.data(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return errno == ENOENT ? ELoadResult::kNoFile : ELoadResult::kCorrupted;
    }
    std::array<char, kMaxFileSize + 1U> text{};
    std::size_t length = 0U;
    bool readError = false;
    while (length < text.size()) {
        const ssize_t got = ::read(fd, text.data() + length, text.size() - length);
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
        length += static_cast<std::size_t>(got);
    }
    ::close(fd);
    if (readError || length > kMaxFileSize) {
        return ELoadResult::kCorrupted;
    }
    return parse(text.data(), length, snapshot) ? ELoadResult::kLoaded : ELoadResult::kCorrupted;
}

}  // namespace cvc::diagnostics
