#include <chrono>
#include <cstddef>
#include <vector>

#include <gtest/gtest.h>

#include "core/clock.hpp"
#include "vehicle/request_rate_limiter.hpp"

using namespace std::chrono_literals;
using cvc::core::TTimePoint;
using cvc::vehicle::CRequestRateLimiter;

// SW_OBD_002
TEST(CRequestRateLimiterTest, AllowsTwentyRequestsInASecond) {
    CRequestRateLimiter limiter;
    TTimePoint now{};
    for (int i = 0; i < 20; ++i) {
        ASSERT_TRUE(limiter.mayRequest(now)) << i;
        limiter.recordRequest(now);
    }

    EXPECT_FALSE(limiter.mayRequest(now));
    EXPECT_FALSE(limiter.mayRequest(now + 999ms));
    EXPECT_TRUE(limiter.mayRequest(now + 1s));
}

// SW_OBD_002
TEST(CRequestRateLimiterTest, NeverMoreThanTwentyInAnySlidingSecond) {
    CRequestRateLimiter limiter;
    std::vector<TTimePoint> sent;
    for (TTimePoint now{}; now < TTimePoint{} + 10s; now += 7ms) {  // Asks far more often than allowed.
        if (limiter.mayRequest(now)) {
            limiter.recordRequest(now);
            sent.push_back(now);
        }
    }

    for (std::size_t i = 20U; i < sent.size(); ++i) {
        EXPECT_GE(sent[i] - sent[i - 20U], 1s) << i;
    }
    EXPECT_GE(sent.size(), 195U);  // About 20 per second.
}

// SW_OBD_002
TEST(CRequestRateLimiterTest, ResetForgetsTheRequests) {
    CRequestRateLimiter limiter;
    for (int i = 0; i < 20; ++i) {
        limiter.recordRequest(TTimePoint{});
    }

    limiter.reset();

    EXPECT_TRUE(limiter.mayRequest(TTimePoint{}));
}
