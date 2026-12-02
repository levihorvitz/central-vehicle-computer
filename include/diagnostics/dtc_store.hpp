#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "diagnostics/dtc.hpp"

namespace cvc::diagnostics {

// The stored DTCs, one record per code, in the order they were first stored (SW_DIAG_002, SW_DIAG_003).
struct SDtcSnapshot {
    static constexpr std::size_t kCapacity = 32U;

    std::array<SDtcRecord, kCapacity> records{};
    std::size_t count = 0U;
};

// The DTC memory of the central computer. Used only on the logic thread.
class CDtcStore final {
public:
    CDtcStore() = default;

    CDtcStore(const CDtcStore&) = delete;
    CDtcStore& operator=(const CDtcStore&) = delete;
    CDtcStore(CDtcStore&&) = delete;
    CDtcStore& operator=(CDtcStore&&) = delete;
    ~CDtcStore() = default;

    // Stores one confirmation of code at time nowUtcMs. Returns false, and counts the code as not stored,
    // when the store is full and code is not in it yet.
    // [SW_DIAG_002] [SW_DIAG_003]
    bool add(TDtcCode code, std::int64_t nowUtcMs) noexcept;

    // [SW_DIAG_007]
    void clear() noexcept;

    // Replaces the content, e.g. with what was read from the file at start-up (SW_DIAG_004).
    void restore(const SDtcSnapshot& snapshot) noexcept;

    [[nodiscard]]
    const SDtcSnapshot& snapshot() const noexcept;

    // Increases with every change, so a reader can tell whether the content changed since it last looked.
    [[nodiscard]]
    std::uint64_t version() const noexcept;

    // Confirmations not stored because the store was full (SW_DIAG_003).
    [[nodiscard]]
    std::uint64_t notStored() const noexcept;

private:
    SDtcSnapshot snapshot_;
    std::uint64_t version_ = 0U;
    std::uint64_t notStored_ = 0U;
};

}  // namespace cvc::diagnostics
