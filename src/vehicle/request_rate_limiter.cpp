#include "vehicle/request_rate_limiter.hpp"

namespace cvc::vehicle {

bool CRequestRateLimiter::mayRequest(core::TTimePoint now) const noexcept {
    return count_ < kMaxRequests || now - sent_[next_] >= kWindow;
}

void CRequestRateLimiter::recordRequest(core::TTimePoint now) noexcept {
    sent_[next_] = now;
    next_ = (next_ + 1U) % kMaxRequests;
    if (count_ < kMaxRequests) {
        ++count_;
    }
}

void CRequestRateLimiter::reset() noexcept {
    next_ = 0U;
    count_ = 0U;
}

}  // namespace cvc::vehicle
