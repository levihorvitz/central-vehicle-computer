// A diagnostic tool for the central computer on the CAN bus: reads or clears its stored DTCs with OBD-II
// services 03 and 04 over ISO-TP (ADR 0014), and runs the self-test of a unit with UDS service 31 (ADR 0016).
// It also reads the stored DTCs of the real vehicle's engine control unit with OBD-II service 03, in
// real-vehicle mode (SYS_VEH_002).
// Usage: diagnostic_tool read|clear [interface]
//        diagnostic_tool selftest engine|brakes|lighting|battery|doors|aircon [interface]
//        diagnostic_tool vehicle-dtcs [interface, default can0]
//        diagnostic_tool --version

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "app/dtc_assignments.hpp"
#include "comm/can_bus.hpp"
#include "comm/message_codec.hpp"
#include "comm/socket_can_bus.hpp"
#include "common/version_option.hpp"
#include "core/system_clock.hpp"
#include "diagnostics/diagnostic_client.hpp"
#include "diagnostics/diagnostic_server.hpp"
#include "diagnostics/dtc.hpp"

namespace {

using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::core::CSystemClock;
using cvc::diagnostics::CDiagnosticClient;
using cvc::diagnostics::CDiagnosticServer;
using cvc::diagnostics::ERequestResult;
using cvc::diagnostics::TDtcCode;
using cvc::diagnostics::TDtcText;

constexpr std::string_view kDefaultInterface = "vcan0";

struct SUnitName {
    std::string_view name;
    cvc::comm::EBitTarget unit;
};

constexpr std::array<SUnitName, 6> kUnits{{
    {"engine", cvc::comm::EBitTarget::kEngine},
    {"brakes", cvc::comm::EBitTarget::kBrakes},
    {"lighting", cvc::comm::EBitTarget::kLighting},
    {"battery", cvc::comm::EBitTarget::kBattery},
    {"doors", cvc::comm::EBitTarget::kDoors},
    {"aircon", cvc::comm::EBitTarget::kAirConditioning},
}};

void printUsage() {
    std::fprintf(stderr,
                 "usage: diagnostic_tool read|clear [interface]\n"
                 "       diagnostic_tool selftest engine|brakes|lighting|battery|doors|aircon [interface]\n"
                 "       diagnostic_tool vehicle-dtcs [interface, default can0]\n"
                 "       diagnostic_tool --version\n");
}

const char* resultText(ERequestResult result) {
    switch (result) {
        case ERequestResult::kOk:
            return "ok";
        case ERequestResult::kSendFailed:
            return "the request could not be sent";
        case ERequestResult::kTimeout:
            return "no response in time (is the central computer running?)";
        case ERequestResult::kInvalidResponse:
            return "invalid response";
    }
    return "?";
}

// The engine control unit of the real vehicle (ISO 15765-4 physical addressing).
constexpr cvc::comm::TMessageId kVehicleEcuRequestId = 0x7E0U;
constexpr cvc::comm::TMessageId kVehicleEcuResponseId = 0x7E8U;
constexpr std::string_view kDefaultVehicleInterface = "can0";

int printDtcs(const CDiagnosticClient::TResponse& response, std::size_t length) {
    const std::uint8_t expected = CDiagnosticServer::kServiceReadDtcs + CDiagnosticServer::kPositiveResponseOffset;
    if (length < 2U || response[0] != expected || length != 2U + 2U * response[1]) {
        std::fprintf(stderr, "unexpected response to service 03\n");
        return EXIT_FAILURE;
    }
    const std::size_t count = response[1];
    std::printf("%zu stored DTC%s\n", count, count == 1U ? "" : "s");
    for (std::size_t i = 0U; i < count; ++i) {
        const auto code = static_cast<TDtcCode>((response[2U + 2U * i] << 8U) | response[3U + 2U * i]);
        TDtcText text{};
        cvc::diagnostics::formatDtc(code, text);
        const char* const description = cvc::app::dtc::describe(code);
        std::printf("  %s  %s\n", text.data(), description != nullptr ? description : "(no description here)");
    }
    return EXIT_SUCCESS;
}

int printSelfTest(const CDiagnosticClient::TResponse& response, std::size_t length, std::uint16_t routine) {
    const std::uint8_t expected =
        CDiagnosticServer::kServiceRoutineControl + CDiagnosticServer::kPositiveResponseOffset;
    if (length != 5U || response[0] != expected || response[1] != CDiagnosticServer::kStartRoutine ||
        ((response[2] << 8U) | response[3]) != routine) {
        std::fprintf(stderr, "unexpected response to service 31\n");
        return EXIT_FAILURE;
    }
    switch (response[4]) {
        case CDiagnosticServer::kSelfTestPassed:
            std::printf("self-test passed\n");
            return EXIT_SUCCESS;
        case CDiagnosticServer::kSelfTestFailed:
            std::printf("self-test FAILED\n");
            return EXIT_FAILURE;
        case CDiagnosticServer::kSelfTestNoResponse:
            std::printf("no response from the unit\n");
            return EXIT_FAILURE;
        default:
            std::fprintf(stderr, "unknown self-test status 0x%02X\n", response[4]);
            return EXIT_FAILURE;
    }
}

// What the command line asks for.
struct SCommand {
    std::array<std::uint8_t, 4> request{};
    std::size_t requestLength = 1U;
    std::uint16_t routine = 0U;  // For selftest.
    bool vehicle = false;        // The real vehicle's engine control unit rather than the central computer.
    std::string_view interfaceName;
};

const SUnitName* findUnit(std::string_view name) {
    for (const SUnitName& unit : kUnits) {
        if (unit.name == name) {
            return &unit;
        }
    }
    return nullptr;
}

bool parseCommand(int argc, char** argv, SCommand& command) {
    const std::string_view name = argc > 1 ? std::string_view(argv[1]) : std::string_view();
    int interfaceArgument = 2;
    if (name == "read" || name == "vehicle-dtcs") {
        command.vehicle = name == "vehicle-dtcs";
        command.request[0] = CDiagnosticServer::kServiceReadDtcs;
    } else if (name == "clear") {
        command.request[0] = CDiagnosticServer::kServiceClearDtcs;
    } else if (name == "selftest" && argc > 2) {
        const SUnitName* const unit = findUnit(argv[2]);
        if (unit == nullptr) {
            return false;
        }
        command.routine =
            static_cast<std::uint16_t>(CDiagnosticServer::kSelfTestRoutineBase + static_cast<unsigned int>(unit->unit));
        command.request = {CDiagnosticServer::kServiceRoutineControl, CDiagnosticServer::kStartRoutine,
                           static_cast<std::uint8_t>(command.routine >> 8U),
                           static_cast<std::uint8_t>(command.routine & 0xFFU)};
        command.requestLength = command.request.size();
        interfaceArgument = 3;
    } else {
        return false;
    }
    if (argc > interfaceArgument) {
        command.interfaceName = argv[interfaceArgument];
    } else {
        command.interfaceName = command.vehicle ? kDefaultVehicleInterface : kDefaultInterface;
    }
    return true;
}

int printResponse(const SCommand& command, const CDiagnosticClient::TResponse& response, std::size_t length) {
    if (length >= 3U && response[0] == CDiagnosticServer::kNegativeResponse) {
        std::fprintf(stderr, "negative response: service 0x%02X, code 0x%02X\n", response[1], response[2]);
        return EXIT_FAILURE;
    }
    switch (command.request[0]) {
        case CDiagnosticServer::kServiceReadDtcs:
            return printDtcs(response, length);
        case CDiagnosticServer::kServiceRoutineControl:
            return printSelfTest(response, length, command.routine);
        default:
            break;
    }
    if (length != 1U ||
        response[0] != CDiagnosticServer::kServiceClearDtcs + CDiagnosticServer::kPositiveResponseOffset) {
        std::fprintf(stderr, "unexpected response to service 04\n");
        return EXIT_FAILURE;
    }
    std::printf("DTCs and faults cleared\n");
    return EXIT_SUCCESS;
}

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("diagnostic_tool", argc, argv)) {
        return EXIT_SUCCESS;
    }

    SCommand command;
    if (!parseCommand(argc, argv, command)) {
        printUsage();
        return EXIT_FAILURE;
    }

    CSystemClock clock;
    CSocketCanBus bus(clock);
    // On the real vehicle only OBD-II requests may leave (SYS_SAFE_001): real-vehicle mode enforces it.
    const EBusMode mode = command.vehicle ? EBusMode::kRealVehicle : EBusMode::kSimulation;
    if (bus.open(command.interfaceName, mode) != EOpenResult::kOpened) {
        std::fprintf(stderr, "cannot open CAN interface %.*s\n", static_cast<int>(command.interfaceName.size()),
                     command.interfaceName.data());
        return EXIT_FAILURE;
    }
    CDiagnosticClient client(bus, command.vehicle ? kVehicleEcuRequestId : CDiagnosticServer::kRequestId,
                             command.vehicle ? kVehicleEcuResponseId : CDiagnosticServer::kResponseId);
    CDiagnosticClient::TResponse response{};
    std::size_t length = 0U;
    const ERequestResult result = client.request(command.request.data(), command.requestLength, response, length);
    bus.close();
    if (result != ERequestResult::kOk) {
        std::fprintf(stderr, "%s\n", resultText(result));
        return EXIT_FAILURE;
    }
    return printResponse(command, response, length);
}
