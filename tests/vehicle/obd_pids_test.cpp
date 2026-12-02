#include <array>
#include <cstdint>
#include <utility>

#include <gtest/gtest.h>

#include "vehicle/obd_pids.hpp"

using cvc::vehicle::decodePid;
using cvc::vehicle::encodePid;
using cvc::vehicle::EObdValue;
using cvc::vehicle::pidInfo;
using cvc::vehicle::valueOfPid;

// SW_OBD_004
TEST(ObdPidsTest, DecodesWithTheSaeJ1979Formulas) {
    const std::array<std::uint8_t, 2> speed{0x58, 0x00};    // 88 km/h.
    const std::array<std::uint8_t, 2> rpm{0x1A, 0xF8};      // 6904 / 4 = 1726 rpm.
    const std::array<std::uint8_t, 2> coolant{0x7B, 0x00};  // 123 - 40 = 83 degC.
    const std::array<std::uint8_t, 2> voltage{0x37, 0x6E};  // 14190 / 1000 V.

    EXPECT_FLOAT_EQ(decodePid(EObdValue::kVehicleSpeed, speed.data()), 88.0F);
    EXPECT_FLOAT_EQ(decodePid(EObdValue::kEngineSpeed, rpm.data()), 1726.0F);
    EXPECT_FLOAT_EQ(decodePid(EObdValue::kCoolantTemp, coolant.data()), 83.0F);
    EXPECT_FLOAT_EQ(decodePid(EObdValue::kModuleVoltage, voltage.data()), 14.19F);
}

// SW_OBD_004
TEST(ObdPidsTest, TheSimulatedEcuEncodesWhatThePollerDecodes) {
    std::array<std::uint8_t, 2> data{};
    for (const auto& [value, physical] :
         {std::pair{EObdValue::kVehicleSpeed, 120.0F}, std::pair{EObdValue::kEngineSpeed, 3150.25F},
          std::pair{EObdValue::kCoolantTemp, -12.0F}, std::pair{EObdValue::kModuleVoltage, 12.6F}}) {
        EXPECT_EQ(encodePid(value, physical, data.data()), pidInfo(value).dataBytes);
        EXPECT_NEAR(decodePid(value, data.data()), physical, 0.001F) << static_cast<int>(value);
    }
}

// SW_OBD_001
TEST(ObdPidsTest, ReadsFourPids) {
    EXPECT_EQ(pidInfo(EObdValue::kVehicleSpeed).pid, 0x0D);
    EXPECT_EQ(pidInfo(EObdValue::kEngineSpeed).pid, 0x0C);
    EXPECT_EQ(pidInfo(EObdValue::kCoolantTemp).pid, 0x05);
    EXPECT_EQ(pidInfo(EObdValue::kModuleVoltage).pid, 0x42);
    EXPECT_EQ(valueOfPid(0x0C), EObdValue::kEngineSpeed);
    EXPECT_FALSE(valueOfPid(0x11).has_value());
}
