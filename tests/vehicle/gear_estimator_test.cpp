#include <cstdint>
#include <optional>

#include <gtest/gtest.h>

#include "vehicle/gear_estimator.hpp"

using cvc::vehicle::CGearEstimator;
using cvc::vehicle::SGearRatios;

namespace {

constexpr SGearRatios kRatios{{130.0F, 70.0F, 47.0F, 36.0F, 29.0F, 0.0F}, 5U};

}  // namespace

// SW_GEAR_001
TEST(CGearEstimatorTest, FindsTheGearOfEachRatio) {
    const CGearEstimator estimator(kRatios);
    for (std::uint8_t gear = 1U; gear <= 5U; ++gear) {
        const float speedKmh = 30.0F;
        const float rpm = speedKmh * kRatios.rpmPerKmh[gear - 1U];
        EXPECT_EQ(estimator.estimate(speedKmh, rpm), gear);
    }
}

// SW_GEAR_001
TEST(CGearEstimatorTest, AcceptsAMeasurementWithinTheTolerance) {
    const CGearEstimator estimator(kRatios);

    EXPECT_EQ(estimator.estimate(50.0F, 50.0F * 47.0F * 1.07F), std::uint8_t{3});
    EXPECT_EQ(estimator.estimate(50.0F, 50.0F * 47.0F * 0.93F), std::uint8_t{3});
}

// SW_GEAR_001
TEST(CGearEstimatorTest, NoGearBetweenTheRatios) {
    const CGearEstimator estimator(kRatios);

    EXPECT_FALSE(estimator.estimate(50.0F, 50.0F * 58.0F).has_value());  // Between 2nd and 3rd: clutch slipping.
    EXPECT_FALSE(estimator.estimate(50.0F, 900.0F).has_value());         // Coasting in neutral.
}

// SW_GEAR_002
TEST(CGearEstimatorTest, NoGearWhenTooSlowOrUnknown) {
    const CGearEstimator estimator(kRatios);

    EXPECT_FALSE(estimator.estimate(9.0F, 9.0F * 130.0F).has_value());
    EXPECT_FALSE(estimator.estimate(20.0F, 500.0F).has_value());
    EXPECT_FALSE(estimator.estimate(std::nullopt, 2000.0F).has_value());
    EXPECT_FALSE(estimator.estimate(50.0F, std::nullopt).has_value());
}
