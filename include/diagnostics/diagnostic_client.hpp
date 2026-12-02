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
// response, sending the flow control a multi-frame response needs. For the diagnostic tool; it waits on the bus,
// so it never runs inside the cycle.
class CDiagnosticClient final {
public:
    using TResponse = std::array<std::uint8_t, iso_tp::kMaxMessageLength>;

    static constexpr core::TDuration kResponseTimeout = std::chrono::seconds(1);

    CDiagnosticClient(comm::ICanBus& bus, comm::TMessageId requestId, comm::TMessageId responseId) noexcept;

    // request: at most 7 bytes. On kOk, response holds responseLength bytes.
    [[nodiscard]]
    ERequestResult request(const std::uint8_t* request, std::size_t requestLength, TResponse& response,
                           std::size_t& responseLength) noexcept;

private:
    // The next frame with the response identifier, or false after kResponseTimeout.
    [[nodiscard]]
    bool receiveResponseFrame(comm::SCanFrame& frame) noexcept;

    comm::ICanBus& bus_;
    comm::TMessageId requestId_;
    comm::TMessageId responseId_;
};

}  // namespace cvc::diagnostics
