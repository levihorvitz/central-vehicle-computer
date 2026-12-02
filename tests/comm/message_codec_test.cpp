#include <array>
#include <cstdint>
#include <limits>
#include <optional>
#include <ostream>

#include <gtest/gtest.h>

#include "comm/can_frame.hpp"
#include "comm/e2e.hpp"
#include "comm/message_codec.hpp"
#include "support/allocation_counter.hpp"

using cvc::comm::decode;
using cvc::comm::EBrakeBitStatus;
using cvc::comm::EEncodeResult;
using cvc::comm::EEngineBitStatus;
using cvc::comm::EEngineState;
using cvc::comm::ELightBitStatus;
using cvc::comm::encode;
using cvc::comm::EVehicleState;
using cvc::comm::kCounterByte;
using cvc::comm::kCrcByte;
using cvc::comm::SBrakeStatus;
using cvc::comm::SDashboardStatus;
using cvc::comm::SEngineStatus;
using cvc::comm::SLightCommand;
using cvc::comm::SLightStatus;
using cvc::comm::SVehicleState;
using cvc::comm::TMessageId;
using cvc::comm::TPayload;
using cvc::test::allocationCount;

namespace cvc::comm {

void PrintTo(EEncodeResult result, std::ostream* os) {
    switch (result) {
        case EEncodeResult::kOk:
            *os << "kOk";
            return;
        case EEncodeResult::kInvalidValue:
            *os << "kInvalidValue";
            return;
    }
}

}  // namespace cvc::comm

namespace {

// Payloads computed with cantools from icd/central_vehicle_computer.dbc, with the alive counter and CRC set to 0.
// The BitStatus signals are Running (raw 0), so these payloads are the same as with DBC 1.0.0.
// Brake pedal pressed, ABS fault, 123.4 bar.
constexpr TPayload kPayloadBraking{0x05, 0xD2, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00};
// Brake pedal pressed, ABS active, ABS fault, 250 bar (the top of the range).
constexpr TPayload kPayloadAtPressureLimit{0x07, 0xC4, 0x09, 0x00, 0x00, 0x00, 0x00, 0x00};
// 3000 rpm, 90 degC, engine running.
constexpr TPayload kPayloadEngineRunning{0xE0, 0x2E, 0x82, 0x01, 0x00, 0x00, 0x00, 0x00};
// 0 rpm, -40 degC (the bottom of the coolant range), engine off.
constexpr TPayload kPayloadEngineCold{0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
// 0 rpm, 215 degC (the top of the coolant range), engine off.
constexpr TPayload kPayloadEngineHot{0x00, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00};
// Brake lights on, low beam off, brake light bulb fault.
constexpr TPayload kPayloadLightStatus{0x05, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
// Brake lights requested.
constexpr TPayload kPayloadLightCommand{0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
// Vehicle state Limited.
constexpr TPayload kPayloadVehicleLimited{0x02, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};

constexpr SBrakeStatus kBraking{true, false, true, 123.4F, 0.0F, EBrakeBitStatus::kRunning};
constexpr SEngineStatus kEngineRunning{3000.0F, 90.0F, EEngineState::kRunning, EEngineBitStatus::kRunning};

void expectBraking(const SBrakeStatus& message) {
    EXPECT_TRUE(message.brakePedalPressed);
    EXPECT_FALSE(message.absActive);
    EXPECT_TRUE(message.absFault);
    ASSERT_TRUE(message.brakePressureBar.has_value());
    EXPECT_FLOAT_EQ(*message.brakePressureBar, 123.4F);
}

// Puts a raw BrakePressure value in bits 8-19, independently of the code under test.
TPayload withRawBrakePressure(std::uint16_t raw) {
    TPayload payload{};
    payload[1] = static_cast<std::uint8_t>(raw & 0xFFU);
    payload[2] = static_cast<std::uint8_t>(raw >> 8U);
    return payload;
}

TPayload filledWith(std::uint8_t value) {
    TPayload payload{};
    payload.fill(value);
    return payload;
}

}  // namespace

// SW_CODEC_001, SW_CODEC_002
TEST(MessageCodecTest, DecodesBrakeStatus) {
    SBrakeStatus message{};
    decode(kPayloadBraking, message);
    expectBraking(message);
}

// SW_CODEC_001, SW_CODEC_002
TEST(MessageCodecTest, EncodesBrakeStatus) {
    TPayload payload{};
    EXPECT_EQ(encode(kBraking, payload), EEncodeResult::kOk);
    EXPECT_EQ(payload, kPayloadBraking);
}

// SW_CODEC_001
TEST(MessageCodecTest, IgnoresTheAliveCounterAndCrcWhenDecoding) {
    TPayload payload = kPayloadBraking;
    payload[kCounterByte] = 0xFF;
    payload[kCrcByte] = 0xFF;
    SBrakeStatus message{};
    decode(payload, message);
    expectBraking(message);
}

// SW_CODEC_002
TEST(MessageCodecTest, RoundsBrakePressureToTheNearestRawValue) {
    TPayload payload{};
    ASSERT_EQ(encode(SBrakeStatus{false, false, false, 12.36F, 0.0F, EBrakeBitStatus::kRunning}, payload),
              EEncodeResult::kOk);
    EXPECT_EQ(payload[1], 0x7C);  // raw 124
    ASSERT_EQ(encode(SBrakeStatus{false, false, false, 12.34F, 0.0F, EBrakeBitStatus::kRunning}, payload),
              EEncodeResult::kOk);
    EXPECT_EQ(payload[1], 0x7B);  // raw 123
}

// SW_CODEC_002
TEST(MessageCodecTest, RoundsBrakePressureHalfwayValuesToEven) {
    // 0.05 and 0.25 bar are exactly 0.5 and 2.5 raw; cantools rounds them to 0 and 2.
    TPayload payload{};
    ASSERT_EQ(encode(SBrakeStatus{false, false, false, 0.05F, 0.0F, EBrakeBitStatus::kRunning}, payload),
              EEncodeResult::kOk);
    EXPECT_EQ(payload[1], 0x00);  // raw 0
    ASSERT_EQ(encode(SBrakeStatus{false, false, false, 0.25F, 0.0F, EBrakeBitStatus::kRunning}, payload),
              EEncodeResult::kOk);
    EXPECT_EQ(payload[1], 0x02);  // raw 2
}

// SW_CODEC_003, SW_CODEC_004
TEST(MessageCodecTest, AcceptsBrakePressureAtTheTopOfTheRange) {
    SBrakeStatus message{};
    decode(kPayloadAtPressureLimit, message);
    ASSERT_TRUE(message.brakePressureBar.has_value());
    EXPECT_FLOAT_EQ(*message.brakePressureBar, 250.0F);

    TPayload payload{};
    EXPECT_EQ(encode(SBrakeStatus{true, true, true, 250.0F, 0.0F, EBrakeBitStatus::kRunning}, payload),
              EEncodeResult::kOk);
    EXPECT_EQ(payload, kPayloadAtPressureLimit);
}

// SW_CODEC_003
TEST(MessageCodecTest, ReportsBrakePressureAboveTheRangeAsInvalid) {
    const std::array<std::uint16_t, 2> raws{2501U, 4095U};
    for (const std::uint16_t raw : raws) {
        SCOPED_TRACE(raw);
        SBrakeStatus message{false, false, false, 5.0F, 0.0F, EBrakeBitStatus::kRunning};
        decode(withRawBrakePressure(raw), message);
        EXPECT_FALSE(message.brakePressureBar.has_value());
    }
}

// SW_CODEC_004
TEST(MessageCodecTest, RejectsBrakePressureOutsideTheRange) {
    // 250.04 and -0.04 both round to a valid raw value: the range applies to the physical value.
    const std::array<float, 3> values{250.04F, -0.04F, std::numeric_limits<float>::quiet_NaN()};
    for (const float value : values) {
        SCOPED_TRACE(value);
        TPayload payload = filledWith(0xA5);
        EXPECT_EQ(encode(SBrakeStatus{true, true, true, value, 0.0F, EBrakeBitStatus::kRunning}, payload),
                  EEncodeResult::kInvalidValue);
        EXPECT_EQ(payload, filledWith(0xA5));
    }
}

// SW_CODEC_004
TEST(MessageCodecTest, RejectsMissingBrakePressure) {
    TPayload payload = filledWith(0xA5);
    EXPECT_EQ(encode(SBrakeStatus{true, false, false, std::nullopt, 0.0F, EBrakeBitStatus::kRunning}, payload),
              EEncodeResult::kInvalidValue);
    EXPECT_EQ(payload, filledWith(0xA5));
}

// SW_CODEC_005
TEST(MessageCodecTest, ClearsUnusedBitsAndKeepsTheAliveCounterAndCrc) {
    TPayload payload = filledWith(0xFF);
    EXPECT_EQ(encode(kBraking, payload), EEncodeResult::kOk);
    const TPayload expected{0x05, 0xD2, 0x04, 0x00, 0x00, 0x00, 0x0F, 0xFF};
    EXPECT_EQ(payload, expected);
}

// SW_CODEC_001, SW_CODEC_002
TEST(MessageCodecTest, DecodesEngineStatus) {
    SEngineStatus message{};
    decode(kPayloadEngineRunning, message);
    ASSERT_TRUE(message.engineSpeedRpm.has_value());
    EXPECT_FLOAT_EQ(*message.engineSpeedRpm, 3000.0F);
    EXPECT_FLOAT_EQ(message.coolantTempDegC, 90.0F);
    ASSERT_TRUE(message.engineState.has_value());
    EXPECT_EQ(*message.engineState, EEngineState::kRunning);
}

// SW_CODEC_001, SW_CODEC_002
TEST(MessageCodecTest, EncodesEngineStatus) {
    TPayload payload{};
    EXPECT_EQ(encode(kEngineRunning, payload), EEncodeResult::kOk);
    EXPECT_EQ(payload, kPayloadEngineRunning);
}

// SW_CODEC_002, SW_CODEC_003, SW_CODEC_004
TEST(MessageCodecTest, AppliesTheCoolantTemperatureOffsetAcrossTheWholeRange) {
    SEngineStatus message{};
    decode(kPayloadEngineCold, message);
    EXPECT_FLOAT_EQ(message.coolantTempDegC, -40.0F);
    decode(kPayloadEngineHot, message);
    EXPECT_FLOAT_EQ(message.coolantTempDegC, 215.0F);

    TPayload payload{};
    ASSERT_EQ(encode(SEngineStatus{0.0F, -40.0F, EEngineState::kOff, EEngineBitStatus::kRunning}, payload),
              EEncodeResult::kOk);
    EXPECT_EQ(payload, kPayloadEngineCold);
    ASSERT_EQ(encode(SEngineStatus{0.0F, 215.0F, EEngineState::kOff, EEngineBitStatus::kRunning}, payload),
              EEncodeResult::kOk);
    EXPECT_EQ(payload, kPayloadEngineHot);
}

// SW_CODEC_003
TEST(MessageCodecTest, ReportsEngineSpeedAboveTheRangeAndUnnamedEngineStateAsInvalid) {
    // 32001 raw is 8000.25 rpm; 3 has no name in the value table of EngineState.
    const TPayload payload{0x01, 0x7D, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00};
    SEngineStatus message = kEngineRunning;
    decode(payload, message);
    EXPECT_FALSE(message.engineSpeedRpm.has_value());
    EXPECT_FALSE(message.engineState.has_value());
}

// SW_CODEC_004
TEST(MessageCodecTest, RejectsCoolantTemperatureOutsideTheRange) {
    // 215.04 and -40.04 both round to a valid raw value: the range applies to the physical value.
    const std::array<float, 3> values{215.04F, -40.04F, std::numeric_limits<float>::quiet_NaN()};
    for (const float value : values) {
        SCOPED_TRACE(value);
        TPayload payload = filledWith(0xA5);
        EXPECT_EQ(encode(SEngineStatus{3000.0F, value, EEngineState::kRunning, EEngineBitStatus::kRunning}, payload),
                  EEncodeResult::kInvalidValue);
        EXPECT_EQ(payload, filledWith(0xA5));
    }
}

// SW_CODEC_004
TEST(MessageCodecTest, RejectsMissingOrUnnamedEngineState) {
    const std::array<std::optional<EEngineState>, 2> states{std::nullopt, static_cast<EEngineState>(3U)};
    for (const std::optional<EEngineState>& state : states) {
        TPayload payload = filledWith(0xA5);
        EXPECT_EQ(encode(SEngineStatus{3000.0F, 90.0F, state, EEngineBitStatus::kRunning}, payload),
                  EEncodeResult::kInvalidValue);
        EXPECT_EQ(payload, filledWith(0xA5));
    }
}

// SW_CODEC_001
TEST(MessageCodecTest, DecodesAndEncodesLightStatus) {
    SLightStatus message{};
    decode(kPayloadLightStatus, message);
    EXPECT_TRUE(message.brakeLightsOn);
    EXPECT_FALSE(message.lowBeamOn);
    EXPECT_TRUE(message.brakeLightBulbFault);

    TPayload payload{};
    EXPECT_EQ(encode(SLightStatus{true, false, true, ELightBitStatus::kRunning}, payload), EEncodeResult::kOk);
    EXPECT_EQ(payload, kPayloadLightStatus);
}

// SW_CODEC_001
TEST(MessageCodecTest, DecodesAndEncodesLightCommand) {
    SLightCommand message{};
    decode(kPayloadLightCommand, message);
    EXPECT_TRUE(message.brakeLightsRequest);

    TPayload payload{};
    EXPECT_EQ(encode(SLightCommand{true}, payload), EEncodeResult::kOk);
    EXPECT_EQ(payload, kPayloadLightCommand);
}

// SW_CODEC_001
TEST(MessageCodecTest, DecodesAndEncodesVehicleState) {
    SVehicleState message{};
    decode(kPayloadVehicleLimited, message);
    EXPECT_EQ(message.vehicleState, EVehicleState::kLimited);

    TPayload payload{};
    EXPECT_EQ(encode(SVehicleState{EVehicleState::kLimited}, payload), EEncodeResult::kOk);
    EXPECT_EQ(payload, kPayloadVehicleLimited);
}

// SW_CODEC_001
TEST(MessageCodecTest, DecodesAndEncodesTheVehicleSpeed) {
    // 87.5 km/h is raw 8750 (0x222E) at 0.01 km/h, in bytes 3 and 4 (DBC 1.3.0).
    constexpr TPayload kPayload{0x00, 0x00, 0x00, 0x2E, 0x22, 0x00, 0x00, 0x00};
    SBrakeStatus message{};
    decode(kPayload, message);
    ASSERT_TRUE(message.vehicleSpeedKmh.has_value());
    EXPECT_FLOAT_EQ(*message.vehicleSpeedKmh, 87.5F);

    message.brakePressureBar = 0.0F;
    TPayload payload{};
    ASSERT_EQ(encode(message, payload), EEncodeResult::kOk);
    EXPECT_EQ(payload[3], 0x2E);
    EXPECT_EQ(payload[4], 0x22);
}

// SW_CODEC_001
TEST(MessageCodecTest, DecodesAndEncodesTheBatteryAndTheBitRequest) {
    // 12.6 V is raw 630 (0x276) at 0.02 V: bits 0-9.
    constexpr TPayload kBattery{0x76, 0x02, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00};
    cvc::comm::SBatteryStatus battery{};
    decode(kBattery, battery);
    ASSERT_TRUE(battery.batteryVoltageV.has_value());
    EXPECT_NEAR(*battery.batteryVoltageV, 12.6F, 0.001F);
    EXPECT_EQ(battery.batteryBitStatus, cvc::comm::EBatteryBitStatus::kPassed);

    cvc::comm::SBitRequest request{};
    request.bitTarget = cvc::comm::EBitTarget::kAirConditioning;
    TPayload payload{};
    ASSERT_EQ(encode(request, payload), EEncodeResult::kOk);
    EXPECT_EQ(payload[0], 0x06);
}

// SW_CODEC_001
TEST(MessageCodecTest, DecodesAndEncodesDashboardStatus) {
    // Amber lamp, 3 active faults, entry 2 is P0217 (0x0217) in bytes 3 and 4 (DBC 1.2.0).
    constexpr TPayload kPayload{0x01, 0x03, 0x02, 0x17, 0x02, 0x00, 0x00, 0x00};
    SDashboardStatus message{};
    decode(kPayload, message);
    EXPECT_TRUE(message.amberLamp);
    EXPECT_FALSE(message.redLamp);
    EXPECT_FALSE(message.alert);
    EXPECT_EQ(message.faultCount, 3.0F);
    EXPECT_EQ(message.faultIndex, 2.0F);
    EXPECT_EQ(message.faultDtc, 535.0F);

    TPayload payload{};
    EXPECT_EQ(encode(message, payload), EEncodeResult::kOk);
    EXPECT_EQ(payload, kPayload);
}

// SW_CODEC_003 SW_CODEC_004
TEST(MessageCodecTest, AFaultCountAbove32IsInvalid) {
    constexpr TPayload kPayload{0x00, 0x21, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
    SDashboardStatus message{};
    decode(kPayload, message);
    EXPECT_FALSE(message.faultCount.has_value());

    message.faultCount = 33.0F;
    TPayload payload = filledWith(0xA5);
    EXPECT_EQ(encode(message, payload), EEncodeResult::kInvalidValue);
    EXPECT_EQ(payload, filledWith(0xA5));
}

// SW_CODEC_004
TEST(MessageCodecTest, RejectsAnUnnamedVehicleState) {
    TPayload payload = filledWith(0xA5);
    EXPECT_EQ(encode(SVehicleState{static_cast<EVehicleState>(4U)}, payload), EEncodeResult::kInvalidValue);
    EXPECT_EQ(payload, filledWith(0xA5));
}

// SW_CODEC_006
TEST(MessageCodecTest, MessagesHaveTheIdentifiersFromTheDbc) {
    EXPECT_EQ(SEngineStatus::kId, TMessageId{0x300});
    EXPECT_EQ(SBrakeStatus::kId, TMessageId{0x100});
    EXPECT_EQ(SLightStatus::kId, TMessageId{0x310});
    EXPECT_EQ(SLightCommand::kId, TMessageId{0x110});
    EXPECT_EQ(SVehicleState::kId, TMessageId{0x200});
    EXPECT_EQ(SDashboardStatus::kId, TMessageId{0x210});
    EXPECT_EQ(cvc::comm::SAcCommand::kId, TMessageId{0x230});
    EXPECT_EQ(cvc::comm::SBitRequest::kId, TMessageId{0x240});
    EXPECT_EQ(cvc::comm::SBatteryStatus::kId, TMessageId{0x320});
    EXPECT_EQ(cvc::comm::SDoorStatus::kId, TMessageId{0x330});
    EXPECT_EQ(cvc::comm::SAcStatus::kId, TMessageId{0x340});
}

// SW_CODEC_007
TEST(MessageCodecTest, DoesNotAllocate) {
    SBrakeStatus brakeStatus{};
    SEngineStatus engineStatus{};
    TPayload payload{};
    const auto before = allocationCount();
    decode(kPayloadBraking, brakeStatus);
    const EEncodeResult brakeResult = encode(kBraking, payload);
    decode(kPayloadEngineRunning, engineStatus);
    const EEncodeResult engineResult = encode(kEngineRunning, payload);
    EXPECT_EQ(allocationCount(), before);
    EXPECT_EQ(brakeResult, EEncodeResult::kOk);
    EXPECT_EQ(engineResult, EEncodeResult::kOk);
}

// SW_CODEC_001, SW_CODEC_003
TEST(MessageCodecTest, EncodesAndDecodesTheBitStatusInBitsFortyAndFortyOne) {
    // BitStatus is at start bit 40, 2 bits, in ENGINE_STATUS, BRAKE_STATUS and LIGHT_STATUS (DBC 1.1.0).
    TPayload payload{};
    ASSERT_EQ(encode(SBrakeStatus{false, false, false, 0.0F, 0.0F, EBrakeBitStatus::kPassed}, payload),
              EEncodeResult::kOk);
    EXPECT_EQ(payload[5], 0x01);
    ASSERT_EQ(encode(SEngineStatus{0.0F, 20.0F, EEngineState::kOff, EEngineBitStatus::kFailed}, payload),
              EEncodeResult::kOk);
    EXPECT_EQ(payload[5], 0x02);
    ASSERT_EQ(encode(SLightStatus{false, false, false, ELightBitStatus::kPassed}, payload), EEncodeResult::kOk);
    EXPECT_EQ(payload[5], 0x01);

    SLightStatus light{};
    TPayload received{};
    received[5] = 0x02;
    decode(received, light);
    EXPECT_EQ(light.lightBitStatus, ELightBitStatus::kFailed);
    received[5] = 0x03;  // No name in the value table.
    decode(received, light);
    EXPECT_FALSE(light.lightBitStatus.has_value());
}
