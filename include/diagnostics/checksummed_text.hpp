#pragma once

#include <cstddef>
#include <cstdint>

// The text files of the central computer, the stored DTCs (ADR 0013) and the fault configuration (ADR 0023),
// end with the line "END <crc>\n": the CRC-32 of everything before that line, in 8 lowercase hex digits.
namespace cvc::diagnostics {

// CRC-32 (IEEE 802.3: polynomial 0x04C11DB7, reflected, initial value and final XOR 0xFFFFFFFF).
[[nodiscard]]
std::uint32_t crc32(const char* data, std::size_t length) noexcept;

// Appends the END line for the first `length` characters of buffer. Returns the new length, or 0 if it does
// not fit in capacity.
[[nodiscard]]
std::size_t appendEndLine(char* buffer, std::size_t length, std::size_t capacity) noexcept;

// Checks that text ends with a well-formed END line whose CRC matches everything before it, and gives the
// length of that content. Returns false otherwise.
[[nodiscard]]
bool verifyEndLine(const char* text, std::size_t length, std::size_t& contentLength) noexcept;

enum class EReadResult : std::uint8_t {
    kRead,
    kNoFile,  // The file does not exist.
    kFailed,  // It cannot be read, or it is larger than the buffer.
};

// Reads a whole small file into buffer, with POSIX calls and no allocation.
[[nodiscard]]
EReadResult readSmallFile(const char* path, char* buffer, std::size_t capacity, std::size_t& length) noexcept;

}  // namespace cvc::diagnostics
