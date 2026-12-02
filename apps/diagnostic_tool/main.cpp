// A diagnostic tool for the central computer on the CAN bus: reads or clears its stored DTCs with OBD-II
// services 03 and 04 over ISO-TP (ADR 0014), and runs the self-test of a unit with UDS service 31 (ADR 0016).
// Usage: diagnostic_tool read|clear [interface]
//        diagnostic_tool selftest engine|brakes|lighting|battery|doors|aircon [interface]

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
                 "       diagnostic_tool selftest engine|brakes|lighting|battery|doors|aircon [interface]\n");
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
        std::printf("  %s  %s\n", text.data(), description != nullptr ? description : "(not assigned)");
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

}  // namespace

int main(int argc, char** argv) {
    const std::string_view command = argc > 1 ? std::string_view(argv[1]) : std::string_view();
    std::array<std::uint8_t, 4> request{};
    std::size_t requestLength = 1U;
    std::uint16_t routine = 0U;
    int interfaceArgument = 2;
    if (command == "read") {
        request[0] = CDiagnosticServer::kServiceReadDtcs;
    } else if (command == "clear") {
        request[0] = CDiagnosticServer::kServiceClearDtcs;
    } else if (command == "selftest" && argc > 2) {
        const std::string_view unitName(argv[2]);
        const SUnitName* found = nullptr;
        for (const SUnitName& unit : kUnits) {
            if (unit.name == unitName) {
                found = &unit;
            }
        }
        if (found == nullptr) {
            printUsage();
            return EXIT_FAILURE;
        }
        routine = static_cast<std::uint16_t>(CDiagnosticServer::kSelfTestRoutineBase +
                                             static_cast<unsigned int>(found->unit));
        request = {CDiagnosticServer::kServiceRoutineControl, CDiagnosticServer::kStartRoutine,
                   static_cast<std::uint8_t>(routine >> 8U), static_cast<std::uint8_t>(routine & 0xFFU)};
        requestLength = request.size();
        interfaceArgument = 3;
    } else {
        printUsage();
        return EXIT_FAILURE;
    }
    const std::string_view interfaceName =
        argc > interfaceArgument ? std::string_view(argv[interfaceArgument]) : kDefaultInterface;
    const std::uint8_t service = request[0];

    CSystemClock clock;
    CSocketCanBus bus(clock);
    if (bus.open(interfaceName, EBusMode::kSimulation) != EOpenResult::kOpened) {
        std::fprintf(stderr, "cannot open CAN interface %.*s\n", static_cast<int>(interfaceName.size()),
                     interfaceName.data());
        return EXIT_FAILURE;
    }
    CDiagnosticClient client(bus, CDiagnosticServer::kRequestId, CDiagnosticServer::kResponseId);
    CDiagnosticClient::TResponse response{};
    std::size_t length = 0U;
    const ERequestResult result = client.request(request.data(), requestLength, response, length);
    bus.close();
    if (result != ERequestResult::kOk) {
        std::fprintf(stderr, "%s\n", resultText(result));
        return EXIT_FAILURE;
    }
    if (length >= 3U && response[0] == CDiagnosticServer::kNegativeResponse) {
        std::fprintf(stderr, "negative response: service 0x%02X, code 0x%02X\n", response[1], response[2]);
        return EXIT_FAILURE;
    }
    if (service == CDiagnosticServer::kServiceReadDtcs) {
        return printDtcs(response, length);
    }
    if (service == CDiagnosticServer::kServiceRoutineControl) {
        return printSelfTest(response, length, routine);
    }
    if (length != 1U ||
        response[0] != CDiagnosticServer::kServiceClearDtcs + CDiagnosticServer::kPositiveResponseOffset) {
        std::fprintf(stderr, "unexpected response to service 04\n");
        return EXIT_FAILURE;
    }
    std::printf("DTCs and faults cleared\n");
    return EXIT_SUCCESS;
}
