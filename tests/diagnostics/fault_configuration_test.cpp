#include <array>
#include <cstddef>
#include <cstdio>
#include <string>

#include <gtest/gtest.h>
#include <unistd.h>

#include "diagnostics/checksummed_text.hpp"
#include "diagnostics/dtc.hpp"
#include "diagnostics/fault_configuration.hpp"
#include "faults/fault_severity.hpp"
#include "support/allocation_counter.hpp"

using cvc::diagnostics::appendEndLine;
using cvc::diagnostics::CFaultConfiguration;
using cvc::diagnostics::EConfigurationError;
using cvc::diagnostics::EConfigurationResult;
using cvc::diagnostics::makeDtc;
using cvc::diagnostics::SFaultDefinition;
using cvc::diagnostics::TDtcCode;
using cvc::faults::EFaultSeverity;
using cvc::test::allocationCount;

namespace {

constexpr TDtcCode kBrakesSilent = makeDtc('U', 0x0121U);
constexpr TDtcCode kAbsFault = makeDtc('C', 0x1001U);
constexpr TDtcCode kDoorOpen = makeDtc('B', 0x1102U);

// Three faults: one with a minimum above Info, as for a safety fault.
constexpr std::array<SFaultDefinition, 3> kDefinitions{{
    {kBrakesSilent, EFaultSeverity::kCritical, EFaultSeverity::kCritical},
    {kAbsFault, EFaultSeverity::kDegraded, EFaultSeverity::kInfo},
    {kDoorOpen, EFaultSeverity::kWarning, EFaultSeverity::kInfo},
}};

// A file with the given lines between the header and the END line, with a correct checksum.
std::string fileWith(const std::string& lines) {
    std::array<char, CFaultConfiguration::kMaxFileSize> buffer{};
    const std::string content = "CVC-FAULTS 1\n" + lines;
    content.copy(buffer.data(), content.size());
    const std::size_t length = appendEndLine(buffer.data(), content.size(), buffer.size());
    EXPECT_NE(length, 0U);
    return std::string(buffer.data(), length);
}

const std::string kAllDefaults = "U0121 Critical\nC1001 Degraded\nB1102 Warning\n";

class CFaultConfigurationTest : public ::testing::Test {
protected:
    bool apply(const std::string& text) { return configuration_.apply(text.data(), text.size()); }

    void expectDefaults() const {
        EXPECT_EQ(configuration_.severityOf(kBrakesSilent), EFaultSeverity::kCritical);
        EXPECT_EQ(configuration_.severityOf(kAbsFault), EFaultSeverity::kDegraded);
        EXPECT_EQ(configuration_.severityOf(kDoorOpen), EFaultSeverity::kWarning);
    }

    CFaultConfiguration configuration_{kDefinitions};
};

}  // namespace

// SW_CFG_002
TEST_F(CFaultConfigurationTest, HasTheDefaultsWithoutAFile) {
    expectDefaults();
    EXPECT_EQ(configuration_.severityOf(makeDtc('P', 0x0217U)), std::nullopt);
}

// SW_CFG_001
TEST_F(CFaultConfigurationTest, AValidFileSetsTheSeverities) {
    ASSERT_TRUE(apply(fileWith("# The brakes\nU0121 Critical\nC1001 Warning\nB1102 Degraded\n")));

    EXPECT_EQ(configuration_.severityOf(kBrakesSilent), EFaultSeverity::kCritical);
    EXPECT_EQ(configuration_.severityOf(kAbsFault), EFaultSeverity::kWarning);
    EXPECT_EQ(configuration_.severityOf(kDoorOpen), EFaultSeverity::kDegraded);
    EXPECT_EQ(configuration_.error(), EConfigurationError::kNone);
}

// SW_CFG_001: the lines may come in any order.
TEST_F(CFaultConfigurationTest, AcceptsTheFaultsInAnyOrder) {
    ASSERT_TRUE(apply(fileWith("B1102 Info\nU0121 Critical\nC1001 Critical\n")));

    EXPECT_EQ(configuration_.severityOf(kDoorOpen), EFaultSeverity::kInfo);
    EXPECT_EQ(configuration_.severityOf(kAbsFault), EFaultSeverity::kCritical);
}

// SW_CFG_002: each kind of fault in a file keeps every default.
struct SInvalidFile {
    const char* name;
    std::string text;
    EConfigurationError error;
    std::size_t line;
};

class CFaultConfigurationInvalidTest : public CFaultConfigurationTest,
                                       public ::testing::WithParamInterface<SInvalidFile> {};

TEST_P(CFaultConfigurationInvalidTest, RejectsTheWholeFileAndKeepsTheDefaults) {
    EXPECT_FALSE(apply(GetParam().text));

    expectDefaults();
    EXPECT_EQ(configuration_.error(), GetParam().error);
    EXPECT_EQ(configuration_.errorLine(), GetParam().line);
}

INSTANTIATE_TEST_SUITE_P(
    InvalidFiles, CFaultConfigurationInvalidTest,
    ::testing::Values(SInvalidFile{"WrongHeader", "CVC-FAULTS 2\n" + kAllDefaults + "END 00000000\n",
                                   EConfigurationError::kWrongHeader, 1U},
                      SInvalidFile{"NoEndLine", "CVC-FAULTS 1\n" + kAllDefaults, EConfigurationError::kWrongChecksum,
                                   0U},
                      SInvalidFile{"EditedWithoutNewChecksum",
                                   [] {
                                       std::string text = fileWith(kAllDefaults);
                                       text.replace(text.find("C1001 Degraded"), 14U, "C1001 Critical");
                                       return text;
                                   }(),
                                   EConfigurationError::kWrongChecksum, 0U},
                      SInvalidFile{"MalformedLine", fileWith("U0121 Critical\nC1001\nB1102 Warning\n"),
                                   EConfigurationError::kMalformedLine, 3U},
                      SInvalidFile{"NotADtc", fileWith("U0121 Critical\nX1001 Degraded\nB1102 Warning\n"),
                                   EConfigurationError::kMalformedLine, 3U},
                      SInvalidFile{"UnknownFault", fileWith(kAllDefaults + "P0217 Degraded\n"),
                                   EConfigurationError::kUnknownFault, 5U},
                      SInvalidFile{"DuplicateFault", fileWith(kAllDefaults + "B1102 Degraded\n"),
                                   EConfigurationError::kDuplicateFault, 5U},
                      SInvalidFile{"UnknownSeverity", fileWith("U0121 Critical\nC1001 Severe\nB1102 Warning\n"),
                                   EConfigurationError::kUnknownSeverity, 3U},
                      SInvalidFile{"BelowMinimum", fileWith("U0121 Degraded\nC1001 Degraded\nB1102 Warning\n"),
                                   EConfigurationError::kBelowMinimum, 2U},
                      SInvalidFile{"MissingFault", fileWith("U0121 Critical\nC1001 Degraded\n"),
                                   EConfigurationError::kMissingFault, 0U}),
    [](const ::testing::TestParamInfo<SInvalidFile>& param) {
        return std::string(param.param.name);
    });

// SW_CFG_002: a valid file applied before is kept when a later one is rejected.
TEST_F(CFaultConfigurationTest, ARejectedFileChangesNothing) {
    ASSERT_TRUE(apply(fileWith("U0121 Critical\nC1001 Warning\nB1102 Warning\n")));

    EXPECT_FALSE(apply(fileWith("U0121 Critical\nC1001 Critical\n")));

    EXPECT_EQ(configuration_.severityOf(kAbsFault), EFaultSeverity::kWarning);
}

// SW_CFG_003
TEST_F(CFaultConfigurationTest, LoadsAFile) {
    const std::string path = ::testing::TempDir() + "cvc_faults_" + std::to_string(::getpid()) + ".cfg";
    const std::string text = fileWith("U0121 Critical\nC1001 Warning\nB1102 Warning\n");
    std::FILE* const file = std::fopen(path.c_str(), "wb");
    ASSERT_NE(file, nullptr);
    ASSERT_EQ(std::fwrite(text.data(), 1U, text.size(), file), text.size());
    ASSERT_EQ(std::fclose(file), 0);

    EXPECT_EQ(configuration_.load(path.c_str()), EConfigurationResult::kLoaded);
    EXPECT_EQ(configuration_.severityOf(kAbsFault), EFaultSeverity::kWarning);
    std::remove(path.c_str());
}

// SW_CFG_003
TEST_F(CFaultConfigurationTest, AMissingFileKeepsTheDefaults) {
    EXPECT_EQ(configuration_.load("/nonexistent/cvc_faults.cfg"), EConfigurationResult::kNoFile);

    expectDefaults();
    EXPECT_EQ(configuration_.error(), EConfigurationError::kNone);
}

// SW_CFG_002
TEST_F(CFaultConfigurationTest, AnUnreadableFileIsInvalid) {
    EXPECT_EQ(configuration_.load(::testing::TempDir().c_str()), EConfigurationResult::kInvalid);  // A directory.

    expectDefaults();
    EXPECT_EQ(configuration_.error(), EConfigurationError::kUnreadable);
}

// ADR 0005: parsing uses fixed buffers only.
TEST_F(CFaultConfigurationTest, DoesNotAllocate) {
    const std::string text = fileWith(kAllDefaults);

    const std::size_t before = allocationCount();
    const bool applied = configuration_.apply(text.data(), text.size());
    const std::size_t after = allocationCount();

    EXPECT_TRUE(applied);
    EXPECT_EQ(after - before, 0U);
}
