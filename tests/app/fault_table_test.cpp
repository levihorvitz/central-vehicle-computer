#include <cstddef>
#include <string>

#include <gtest/gtest.h>

#include "app/detail/unit_fault_dtcs.hpp"
#include "app/dtc_assignments.hpp"
#include "app/fault_table.hpp"
#include "diagnostics/dtc.hpp"
#include "diagnostics/fault_configuration.hpp"
#include "diagnostics/unit_dtcs.hpp"
#include "faults/fault_severity.hpp"

namespace cvc::app {
namespace {

using diagnostics::SUnitDtcs;
using diagnostics::TDtcCode;
using faults::EFaultSeverity;

bool isConfigurable(TDtcCode dtc) {
    for (const diagnostics::SFaultDefinition& fault : kFaultDefinitions) {
        if (fault.dtc == dtc) {
            return true;
        }
    }
    return false;
}

// Every fault of every source is configurable, except the fault of a rejected configuration itself.
// SW_CFG_001 SW_DIAG_001
TEST(FaultTableTest, EveryFaultOfEverySourceIsConfigurable) {
    const SUnitDtcs sources[] = {detail::healthDtcs(),         detail::engineDtcs(), detail::brakesDtcs(),
                                 detail::batteryDtcs(),        detail::doorsDtcs(),  detail::lightingDtcs(),
                                 detail::airConditioningDtcs()};
    std::size_t faults = 0U;
    for (const SUnitDtcs& source : sources) {
        for (const TDtcCode dtc : {source.silence, source.selfTest}) {
            if (dtc != diagnostics::kNoDtc) {
                EXPECT_TRUE(isConfigurable(dtc)) << dtc;
                ++faults;
            }
        }
        for (const TDtcCode dtc : source.faults) {
            if (dtc != diagnostics::kNoDtc && dtc != dtc::kInvalidConfiguration) {
                EXPECT_TRUE(isConfigurable(dtc)) << dtc;
                ++faults;
            }
        }
    }
    EXPECT_EQ(faults, kFaultDefinitions.size());  // And no configurable fault without a source.
    EXPECT_FALSE(isConfigurable(dtc::kInvalidConfiguration));
}

// SW_CFG_004: the safety faults cannot be configured below Critical.
TEST(FaultTableTest, TheSilenceAndSelfTestOfTheEngineAndBrakesAreAtLeastCritical) {
    for (const diagnostics::SFaultDefinition& fault : kFaultDefinitions) {
        const bool safety = fault.dtc == dtc::kEngineSilent || fault.dtc == dtc::kEngineSelfTestFailed ||
                            fault.dtc == dtc::kBrakesSilent || fault.dtc == dtc::kBrakesSelfTestFailed;
        EXPECT_EQ(fault.minimumSeverity, safety ? EFaultSeverity::kCritical : EFaultSeverity::kInfo) << fault.dtc;
        EXPECT_GE(fault.defaultSeverity, fault.minimumSeverity) << fault.dtc;
    }
}

// The configuration file in the repository is valid and holds every default severity.
// SW_CFG_001 SW_CFG_005
TEST(FaultTableTest, TheShippedConfigurationHoldsTheDefaults) {
    diagnostics::CFaultConfiguration configuration{kFaultDefinitions};
    const std::string path = std::string(CVC_SOURCE_DIR) + "/config/faults.cfg";

    ASSERT_EQ(configuration.load(path.c_str()), diagnostics::EConfigurationResult::kLoaded)
        << diagnostics::describe(configuration.error()) << " at line " << configuration.errorLine();
    for (const diagnostics::SFaultDefinition& fault : kFaultDefinitions) {
        EXPECT_EQ(configuration.severityOf(fault.dtc), fault.defaultSeverity) << fault.dtc;
    }
}

}  // namespace
}  // namespace cvc::app
