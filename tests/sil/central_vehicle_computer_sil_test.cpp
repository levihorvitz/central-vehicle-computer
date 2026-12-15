// Software-in-the-loop test of the whole central computer against the system requirements: the real
// CCentralVehicleComputer::run() (start-up, receive thread, every task, DTC writer, shutdown) with the six
// simulated units around it, in the fake clock's time. See docs/design/sil_test.md.

#include <gtest/gtest.h>
#include <unistd.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <optional>
#include <string>

#include "app/central_vehicle_computer.hpp"
#include "app/dtc_assignments.hpp"
#include "app/fault_table.hpp"
#include "app/system_config.hpp"
#include "comm/message_codec.hpp"
#include "diagnostics/checksummed_text.hpp"
#include "diagnostics/dtc.hpp"
#include "diagnostics/dtc_file.hpp"
#include "diagnostics/dtc_store.hpp"
#include "diagnostics/fault_configuration.hpp"
#include "fakes/fake_clock.hpp"
#include "faults/fault_severity.hpp"
#include "sil/sil_can_bus.hpp"
#include "sil/sil_vehicle.hpp"

namespace cvc::sil {
namespace {

using comm::EVehicleState;
using core::TTimePoint;

// By then every unit has passed its power-on self-test and the vehicle is Normal (it is, after about 220 ms).
constexpr std::size_t kNormalByCycle = 75U;  // 1.5 s

// The time budgets of the system requirements, in milliseconds.
constexpr std::int64_t kCycleMs =  // One cycle: the computer sees a unit's frame in its next cycle.
    std::chrono::duration_cast<std::chrono::milliseconds>(app::kCyclePeriod).count();
constexpr std::int64_t kDetectionMs = 100;    // SYS_MON_002: a silent unit is detected.
constexpr std::int64_t kConfirmationMs = 60;  // SYS_FAULT_002: a fault is confirmed.
constexpr std::int64_t kReactionMs = 40;      // SYS_LIGHT_001/002, SYS_STATE_002/003: the system reacts.
constexpr std::int64_t kDisplayMs = 100;      // SYS_DISP_002/003: the dashboard shows the lamp.
constexpr std::int64_t kStartupMs = 60'000;   // SYS_BOOT_002: normal operation after power-on.

class CCentralVehicleComputerSilTest : public ::testing::Test {
protected:
    void SetUp() override {
        std::remove(dtcFilePath_.c_str());
        std::remove(faultConfigurationPath_.c_str());  // No file: the default severities.
        ASSERT_TRUE(vehicle_.open());
    }

    void TearDown() override {
        std::remove(dtcFilePath_.c_str());
        std::remove(faultConfigurationPath_.c_str());
    }

    // Writes a fault configuration file with every default severity, except those given, and with its
    // checksum; corrupt makes the checksum wrong.
    void writeFaultConfiguration(diagnostics::TDtcCode changed, faults::EFaultSeverity severity,
                                 bool corrupt = false) const {
        std::string text = "CVC-FAULTS 1\n";
        for (const diagnostics::SFaultDefinition& fault : app::kFaultDefinitions) {
            diagnostics::TDtcText code{};
            diagnostics::formatDtc(fault.dtc, code);
            const faults::EFaultSeverity value = fault.dtc == changed ? severity : fault.defaultSeverity;
            text += std::string(code.data()) + " " + severityName(value) + "\n";
        }
        std::array<char, diagnostics::CFaultConfiguration::kMaxFileSize> buffer{};
        text.copy(buffer.data(), text.size());
        const std::size_t length = diagnostics::appendEndLine(buffer.data(), text.size(), buffer.size());
        ASSERT_NE(length, 0U);
        if (corrupt) {
            buffer[length - 2U] = buffer[length - 2U] == '0' ? '1' : '0';
        }
        std::FILE* const file = std::fopen(faultConfigurationPath_.c_str(), "wb");
        ASSERT_NE(file, nullptr);
        ASSERT_EQ(std::fwrite(buffer.data(), 1U, length, file), length);
        ASSERT_EQ(std::fclose(file), 0);
    }

    static const char* severityName(faults::EFaultSeverity severity) {
        switch (severity) {
            case faults::EFaultSeverity::kInfo:
                return "Info";
            case faults::EFaultSeverity::kWarning:
                return "Warning";
            case faults::EFaultSeverity::kDegraded:
                return "Degraded";
            case faults::EFaultSeverity::kCritical:
                return "Critical";
        }
        return "?";
    }

    // Runs the computer for the given number of cycles with the scenario.
    void run(std::size_t cycles, CSilVehicle::TScenario scenario = {}) {
        ASSERT_TRUE(vehicle_.run(computer_, cycles, std::move(scenario)));
        ASSERT_TRUE(vehicle_.framesAlwaysReceived());
    }

    // The DTCs the computer wrote to its file at shutdown.
    diagnostics::SDtcSnapshot storedDtcs() const {
        const diagnostics::CDtcFile file(dtcFilePath_.c_str());
        diagnostics::SDtcSnapshot stored;
        EXPECT_EQ(file.load(stored), diagnostics::ELoadResult::kLoaded);
        return stored;
    }

    static bool contains(const diagnostics::SDtcSnapshot& stored, diagnostics::TDtcCode code) {
        for (std::size_t i = 0U; i < stored.count; ++i) {
            if (stored.records.at(i).code == code) {
                return true;
            }
        }
        return false;
    }

    // Milliseconds from `from` to `to`; fails the test if `to` never happened.
    static std::int64_t msSince(TTimePoint from, const std::optional<TTimePoint>& to) {
        EXPECT_TRUE(to.has_value());
        return std::chrono::duration_cast<std::chrono::milliseconds>(to.value_or(from) - from).count();
    }

    test::CFakeClock clock_;
    CSilCanBus bus_{clock_};
    CSilVehicle vehicle_{clock_, bus_};
    // One file per test process, so tests running in parallel do not share it.
    const std::string dtcFilePath_ = ::testing::TempDir() + "cvc_sil_dtcs_" + std::to_string(::getpid()) + ".txt";
    const std::string faultConfigurationPath_ =
        ::testing::TempDir() + "cvc_sil_faults_" + std::to_string(::getpid()) + ".cfg";
    app::CCentralVehicleComputer computer_{
        clock_, bus_, "sil0", dtcFilePath_.c_str(), faultConfigurationPath_.c_str(), &vehicle_};
};

// SYS_STATE_001 SYS_BOOT_001 SYS_BOOT_002
TEST_F(CCentralVehicleComputerSilTest, WithEveryUnitHealthyTheVehicleIsNormalWithNoLampAndNoDtc) {
    run(kNormalByCycle);

    EXPECT_EQ(vehicle_.vehicleState(), EVehicleState::kNormal);
    EXPECT_LE(msSince(TTimePoint{}, vehicle_.enteredAt(EVehicleState::kNormal)), kStartupMs);
    ASSERT_TRUE(vehicle_.dashboard().has_value());
    EXPECT_FALSE(vehicle_.dashboard()->amberLamp);
    EXPECT_FALSE(vehicle_.dashboard()->redLamp);
    EXPECT_FALSE(vehicle_.lighting().brakeLightsOn());
    EXPECT_EQ(storedDtcs().count, 0U);
}

// SYS_LIGHT_001 SYS_LIGHT_002
TEST_F(CCentralVehicleComputerSilTest, TheBrakeLightsFollowThePedalWithin40ms) {
    TTimePoint pressedAt{};
    TTimePoint releasedAt{};
    run(kNormalByCycle + 20U, [&](std::size_t cycle) {
        if (cycle == kNormalByCycle) {
            pressedAt = clock_.now();
            vehicle_.brakes().setPedalPressed(true);
        } else if (cycle == kNormalByCycle + 10U) {
            releasedAt = clock_.now();
            vehicle_.brakes().setPedalPressed(false);
        }
    });

    EXPECT_LE(msSince(pressedAt, vehicle_.brakeLightsOnAt()), kReactionMs);
    EXPECT_LE(msSince(releasedAt, vehicle_.brakeLightsOffAt()), kReactionMs);
    EXPECT_FALSE(vehicle_.lighting().brakeLightsOn());
    EXPECT_EQ(vehicle_.vehicleState(), EVehicleState::kNormal);
}

// A silent brake unit is a Critical fault: the vehicle enters Safe, the brake lights turn on (the pedal is
// unknown), the red lamp shows, and the DTC is stored.
// SYS_MON_002 SYS_FAULT_002 SYS_STATE_003 SYS_STATE_005 SYS_DISP_003 SYS_FAULT_004
TEST_F(CCentralVehicleComputerSilTest, ASilentBrakeUnitPutsTheVehicleInSafeWithTheBrakeLightsOn) {
    TTimePoint lastMessageAt{};
    run(kNormalByCycle + 25U, [&](std::size_t cycle) {
        if (cycle == kNormalByCycle) {
            lastMessageAt = clock_.now() - app::kCyclePeriod;  // Sent in the previous cycle.
            vehicle_.brakes().setSending(false);
        }
    });

    // Detected, then confirmed, then Safe.
    const std::int64_t toSafe = msSince(lastMessageAt, vehicle_.enteredAt(EVehicleState::kSafe));
    EXPECT_GE(toSafe, kConfirmationMs);
    EXPECT_LE(toSafe, kDetectionMs + kConfirmationMs + kReactionMs);
    EXPECT_LE(msSince(lastMessageAt, vehicle_.redLampOnAt()), kDetectionMs + kConfirmationMs + kDisplayMs);
    EXPECT_EQ(vehicle_.vehicleState(), EVehicleState::kSafe);
    EXPECT_TRUE(vehicle_.lighting().brakeLightsOn());
    EXPECT_TRUE(contains(storedDtcs(), app::dtc::kBrakesSilent));
}

// A coolant temperature over 110 °C is a Degraded fault: confirmed after 60 ms, the vehicle enters Limited
// and the amber lamp shows; the DTC is stored.
// SYS_FAULT_002 SYS_STATE_002 SYS_DISP_002 SYS_FAULT_004
TEST_F(CCentralVehicleComputerSilTest, AnOverheatedEnginePutsTheVehicleInLimitedWithTheAmberLamp) {
    TTimePoint overheatedAt{};
    run(kNormalByCycle + 15U, [&](std::size_t cycle) {
        if (cycle == kNormalByCycle) {
            overheatedAt = clock_.now();
            vehicle_.engine().setCoolantTempDegC(115.0F);
        }
    });

    // The computer sees the value in its next cycle, confirms it, and enters Limited.
    const std::int64_t toLimited = msSince(overheatedAt, vehicle_.enteredAt(EVehicleState::kLimited));
    EXPECT_GE(toLimited, kConfirmationMs);
    EXPECT_LE(toLimited, kCycleMs + kConfirmationMs + kReactionMs);
    EXPECT_LE(msSince(overheatedAt, vehicle_.amberLampOnAt()), kCycleMs + kConfirmationMs + kDisplayMs);
    EXPECT_EQ(vehicle_.vehicleState(), EVehicleState::kLimited);
    ASSERT_TRUE(vehicle_.dashboard().has_value());
    EXPECT_FALSE(vehicle_.dashboard()->redLamp);
    EXPECT_TRUE(contains(storedDtcs(), app::dtc::kCoolantTempHigh));
}

// A bus-off of the computer's CAN controller is a Critical fault. While bus-off the computer hears and sends
// nothing; once the controller is restarted it sends again: the vehicle is Safe, the red lamp shows, and the
// DTC is stored. The fault stays after the restart, as every Critical fault does.
// SYS_FAULT_002 SYS_STATE_003 SYS_STATE_005 SYS_DISP_003 SYS_FAULT_004 SYS_FAULT_005
TEST_F(CCentralVehicleComputerSilTest, ABusOffPutsTheVehicleInSafeAndItSendsAgainAfterTheRestart) {
    constexpr std::size_t kBusOffCycles = 10U;  // 200 ms.
    TTimePoint restartedAt{};
    run(kNormalByCycle + kBusOffCycles + 25U, [&](std::size_t cycle) {
        if (cycle == kNormalByCycle) {
            bus_.enterBusOff();
        } else if (cycle == kNormalByCycle + kBusOffCycles) {
            restartedAt = clock_.now();
            bus_.restartAfterBusOff();
        }
    });

    EXPECT_EQ(bus_.busOffCount(), 1U);
    // Safe was entered during the bus-off, but the units learn it only from the first message after it.
    EXPECT_GE(msSince(restartedAt, vehicle_.enteredAt(EVehicleState::kSafe)), 0);
    EXPECT_EQ(vehicle_.vehicleState(), EVehicleState::kSafe);
    ASSERT_TRUE(vehicle_.dashboard().has_value());
    EXPECT_TRUE(vehicle_.dashboard()->redLamp);
    EXPECT_TRUE(contains(storedDtcs(), app::dtc::kCanBusOff));
}

// The configured severity is used: with the coolant fault configured Critical instead of Degraded, an
// overheated engine puts the vehicle in Safe and lights the red lamp.
// SYS_FAULT_001 SYS_STATE_003 SYS_DISP_003
TEST_F(CCentralVehicleComputerSilTest, AConfiguredSeverityDecidesTheVehicleState) {
    writeFaultConfiguration(app::dtc::kCoolantTempHigh, faults::EFaultSeverity::kCritical);

    run(kNormalByCycle + 15U, [&](std::size_t cycle) {
        if (cycle == kNormalByCycle) {
            vehicle_.engine().setCoolantTempDegC(115.0F);
        }
    });

    EXPECT_EQ(vehicle_.vehicleState(), EVehicleState::kSafe);
    ASSERT_TRUE(vehicle_.dashboard().has_value());
    EXPECT_TRUE(vehicle_.dashboard()->redLamp);
    EXPECT_FALSE(contains(storedDtcs(), app::dtc::kInvalidConfiguration));
}

// A rejected configuration file leaves the default severities and is a Warning fault of the central
// computer: the amber lamp shows, the vehicle stays Normal, and the DTC is stored.
// SYS_FAULT_001 SYS_DISP_002 SYS_FAULT_004
TEST_F(CCentralVehicleComputerSilTest, ARejectedConfigurationKeepsTheDefaultsAndIsReported) {
    writeFaultConfiguration(app::dtc::kCoolantTempHigh, faults::EFaultSeverity::kCritical, true);

    run(kNormalByCycle + 15U, [&](std::size_t cycle) {
        if (cycle == kNormalByCycle) {
            vehicle_.engine().setCoolantTempDegC(115.0F);
        }
    });

    EXPECT_EQ(vehicle_.vehicleState(), EVehicleState::kLimited);  // The default: Degraded.
    ASSERT_TRUE(vehicle_.dashboard().has_value());
    EXPECT_TRUE(vehicle_.dashboard()->amberLamp);
    EXPECT_TRUE(contains(storedDtcs(), app::dtc::kInvalidConfiguration));
}

}  // namespace
}  // namespace cvc::sil
