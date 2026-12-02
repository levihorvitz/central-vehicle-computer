// A diagnostic tool for the central computer on the CAN bus: reads or clears its stored DTCs with OBD-II
// services 03 and 04 over ISO-TP (ADR 0014).
// Usage: diagnostic_tool read|clear [interface]

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include "app/dtc_assignments.hpp"
#include "comm/can_bus.hpp"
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

const char* resultText(ERequestResult result) {
    switch (result) {
        case ERequestResult::kOk:
            return "ok";
        case ERequestResult::kSendFailed:
            return "the request could not be sent";
        case ERequestResult::kTimeout:
            return "no response within 1 s (is the central computer running?)";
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

}  // namespace

int main(int argc, char** argv) {
    const std::string_view command = argc > 1 ? std::string_view(argv[1]) : std::string_view();
    const std::string_view interfaceName = argc > 2 ? std::string_view(argv[2]) : kDefaultInterface;
    std::uint8_t service = 0U;
    if (command == "read") {
        service = CDiagnosticServer::kServiceReadDtcs;
    } else if (command == "clear") {
        service = CDiagnosticServer::kServiceClearDtcs;
    } else {
        std::fprintf(stderr, "usage: diagnostic_tool read|clear [interface]\n");
        return EXIT_FAILURE;
    }

    CSystemClock clock;
    CSocketCanBus bus(clock);
    if (bus.open(interfaceName, EBusMode::kSimulation) != EOpenResult::kOpened) {
        std::fprintf(stderr, "cannot open CAN interface %.*s\n", static_cast<int>(interfaceName.size()),
                     interfaceName.data());
        return EXIT_FAILURE;
    }
    CDiagnosticClient client(bus, CDiagnosticServer::kRequestId, CDiagnosticServer::kResponseId);
    const std::array<std::uint8_t, 1> request{service};
    CDiagnosticClient::TResponse response{};
    std::size_t length = 0U;
    const ERequestResult result = client.request(request.data(), request.size(), response, length);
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
    if (length != 1U ||
        response[0] != CDiagnosticServer::kServiceClearDtcs + CDiagnosticServer::kPositiveResponseOffset) {
        std::fprintf(stderr, "unexpected response to service 04\n");
        return EXIT_FAILURE;
    }
    std::printf("DTCs and faults cleared\n");
    return EXIT_SUCCESS;
}
