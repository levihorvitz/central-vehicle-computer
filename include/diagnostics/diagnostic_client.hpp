#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "core/clock.hpp"
#include "diagnostics/iso_tp.hpp"

namespace cvc::diagnostics {

enum class ERequestResult : std::uint8_t {
    kOk,
    kSendFailed,
    kTimeout,
    kInvalidResponse,
};

// The tester side of a diagnostic request: sends a request in one ISO-TP single frame and receives the
// response, sending the flow control a multi-frame response needs, and waiting on after a response pending. For the
// diagnostic tool; it waits on the bus, so it never runs inside the cycle.
class CDiagnosticClient final {
public:
    using TResponse = std::array<std::uint8_t, iso_tp::kMaxMessageLength>;

    static constexpr core::TDuration kResponseTimeout = std::chrono::seconds(1);
    // After a response pending: P2*server_max, 5 s by default (ISO 14229-2).
    static constexpr core::TDuration kPendingResponseTimeout = std::chrono::seconds(5);
    static constexpr std::uint8_t kPositiveResponseOffset = 0x40U;
    static constexpr std::uint8_t kNegativeResponse = 0x7FU;
    static constexpr std::uint8_t kResponsePending = 0x78U;

    CDiagnosticClient(comm::ICanBus& bus, comm::TMessageId requestId, comm::TMessageId responseId) noexcept;

    // request: at most 7 bytes. On kOk, response holds responseLength bytes. Only an answer to the service of
    // the request counts; other answers on the response identifier are ignored (SW_DIAG_013).
    [[nodiscard]]
    ERequestResult request(const std::uint8_t* request, std::size_t requestLength, TResponse& response,
                           std::size_t& responseLength) noexcept;

private:
    using TDeadline = std::chrono::steady_clock::time_point;

    // Whether a single or first frame starts an answer to the service: its positive response or 7F <service>.
    [[nodiscard]]
    static bool answers(const comm::SCanFrame& frame, std::uint8_t service) noexcept;

    [[nodiscard]]
    static bool isResponsePending(const comm::SCanFrame& frame) noexcept;

    // The next frame with the response identifier that starts an answer to the service, or false at the
    // deadline.
    [[nodiscard]]
    bool receiveAnswer(comm::SCanFrame& frame, std::uint8_t service, TDeadline deadline) noexcept;

    // The next frame with the response identifier, or false at the deadline.
    [[nodiscard]]
    bool receiveResponseFrame(comm::SCanFrame& frame, TDeadline deadline) noexcept;

    comm::ICanBus& bus_;
    comm::TMessageId requestId_;
    comm::TMessageId responseId_;
};

}  // namespace cvc::diagnostics
