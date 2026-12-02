#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "diagnostics/dtc_store.hpp"

namespace cvc::diagnostics {

enum class ELoadResult : std::uint8_t {
    kLoaded,
    kNoFile,     // The file does not exist: nothing was stored yet.
    kCorrupted,  // Unreadable, wrong format or wrong CRC: the content is not used.
};

// Reads and writes the stored DTCs in the file format of ADR 0013. Uses only fixed buffers and POSIX calls.
class CDtcFile final {
public:
    static constexpr std::size_t kMaxFileSize = 4096U;

    // [SW_DIAG_004]
    explicit CDtcFile(const char* path) noexcept;

    // Whether the path fitted; save() and load() fail otherwise.
    [[nodiscard]]
    bool isValid() const noexcept;

    // Replaces the file atomically: a power loss leaves either the old or the new content (SW_DIAG_004).
    // Blocks for the time of the disk write, so it is never called on the logic thread.
    [[nodiscard]]
    bool save(const SDtcSnapshot& snapshot) const noexcept;

    // [SW_DIAG_004] [SW_DIAG_005]
    [[nodiscard]]
    ELoadResult load(SDtcSnapshot& snapshot) const noexcept;

    // The text of the file for snapshot, without writing it; returns its length, or 0 if it does not fit.
    [[nodiscard]]
    static std::size_t format(const SDtcSnapshot& snapshot, char* buffer, std::size_t capacity) noexcept;

    // [SW_DIAG_005]
    [[nodiscard]]
    static bool parse(const char* text, std::size_t length, SDtcSnapshot& snapshot) noexcept;

private:
    static constexpr std::size_t kMaxPathLength = 256U;

    using TPath = std::array<char, kMaxPathLength>;

    TPath path_{};       // Empty if the path given was too long; then save() and load() fail.
    TPath tempPath_{};   // path_ followed by ".tmp", written first and renamed over path_.
    TPath directory_{};  // The directory of path_, synced after the rename.
};

// CRC-32 (IEEE 802.3: polynomial 0x04C11DB7, reflected, initial value and final XOR 0xFFFFFFFF).
[[nodiscard]]
std::uint32_t crc32(const char* data, std::size_t length) noexcept;

}  // namespace cvc::diagnostics
