#pragma once

#include <array>
#include <chrono>
#include <cstddef>

#include "core/clock.hpp"

namespace cvc::vehicle {

// Allows at most kMaxRequests requests in any window of kWindow (SYS_SAFE_002): it keeps the times of the
// last kMaxRequests requests and allows another only when the oldest of them is at least kWindow old. A
// sliding window, so no burst at a window edge can exceed the limit.
class CRequestRateLimiter final {
public:
    static constexpr std::size_t kMaxRequests = 20U;                     // [SW_OBD_002]
    static constexpr core::TDuration kWindow = std::chrono::seconds(1);  // [SW_OBD_002]

    // Whether a request may be sent now. Does not record it.
    [[nodiscard]]
    bool mayRequest(core::TTimePoint now) const noexcept;

    // Records a request sent now; call only after mayRequest(now) returned true.
    void recordRequest(core::TTimePoint now) noexcept;

    void reset() noexcept;

private:
    std::array<core::TTimePoint, kMaxRequests> sent_{};  // Ring of the last kMaxRequests request times.
    std::size_t next_ = 0U;                              // The oldest entry, overwritten next.
    std::size_t count_ = 0U;
};

}  // namespace cvc::vehicle
