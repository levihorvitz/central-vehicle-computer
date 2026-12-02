#include "diagnostics/diagnostic_client.hpp"

#include <algorithm>
#include <chrono>

namespace cvc::diagnostics {

using iso_tp::EFrameType;

CDiagnosticClient::CDiagnosticClient(comm::ICanBus& bus, comm::TMessageId requestId,
                                     comm::TMessageId responseId) noexcept
    : bus_(bus), requestId_(requestId), responseId_(responseId) {}

ERequestResult CDiagnosticClient::request(const std::uint8_t* request, std::size_t requestLength, TResponse& response,
                                          std::size_t& responseLength) noexcept {
    if (requestLength == 0U || requestLength > iso_tp::kSingleFrameMaxData) {
        return ERequestResult::kSendFailed;
    }
    comm::SCanFrame frame = iso_tp::paddedFrame(requestId_);
    frame.data[0] = static_cast<std::uint8_t>(requestLength);
    std::copy(request, request + requestLength, frame.data.begin() + 1);
    if (bus_.send(frame) != comm::ESendResult::kAccepted) {
        return ERequestResult::kSendFailed;
    }

    comm::SCanFrame received;
    if (!receiveResponseFrame(received)) {
        return ERequestResult::kTimeout;
    }
    switch (iso_tp::frameType(received)) {
        case EFrameType::kSingle: {
            const std::size_t length = received.data[0] & 0x0FU;
            if (length == 0U || length > iso_tp::kSingleFrameMaxData) {
                return ERequestResult::kInvalidResponse;
            }
            std::copy(received.data.begin() + 1, received.data.begin() + 1 + static_cast<std::ptrdiff_t>(length),
                      response.begin());
            responseLength = length;
            return ERequestResult::kOk;
        }
        case EFrameType::kFirst:
            break;
        case EFrameType::kConsecutive:
        case EFrameType::kFlowControl:
        case EFrameType::kInvalid:
            return ERequestResult::kInvalidResponse;
    }

    const std::size_t length = (static_cast<std::size_t>(received.data[0] & 0x0FU) << 8U) | received.data[1];
    if (length <= iso_tp::kSingleFrameMaxData) {
        return ERequestResult::kInvalidResponse;
    }
    std::copy(received.data.begin() + 2, received.data.end(), response.begin());
    std::size_t done = iso_tp::kFirstFrameData;

    // Continue to send, no block limit, no separation time.
    comm::SCanFrame flowControl = iso_tp::paddedFrame(requestId_);
    flowControl.data[0] = 0x30U;
    flowControl.data[1] = 0x00U;
    flowControl.data[2] = 0x00U;
    if (bus_.send(flowControl) != comm::ESendResult::kAccepted) {
        return ERequestResult::kSendFailed;
    }

    std::uint8_t expectedSequence = 1U;
    while (done < length) {
        if (!receiveResponseFrame(received)) {
            return ERequestResult::kTimeout;
        }
        if (iso_tp::frameType(received) != EFrameType::kConsecutive || (received.data[0] & 0x0FU) != expectedSequence) {
            return ERequestResult::kInvalidResponse;
        }
        const std::size_t chunk = std::min(iso_tp::kConsecutiveFrameData, length - done);
        std::copy(received.data.begin() + 1, received.data.begin() + 1 + static_cast<std::ptrdiff_t>(chunk),
                  response.begin() + static_cast<std::ptrdiff_t>(done));
        done += chunk;
        expectedSequence = static_cast<std::uint8_t>((expectedSequence + 1U) & 0x0FU);
    }
    responseLength = length;
    return ERequestResult::kOk;
}

// Other units keep sending while the tool waits, so the timeout is a deadline for the whole wait.
bool CDiagnosticClient::receiveResponseFrame(comm::SCanFrame& frame) noexcept {
    const auto deadline = std::chrono::steady_clock::now() + kResponseTimeout;
    comm::SReceivedFrame received{};
    while (true) {
        const auto remaining = deadline - std::chrono::steady_clock::now();
        if (remaining <= std::chrono::steady_clock::duration::zero()) {
            return false;
        }
        if (bus_.receive(received, std::chrono::duration_cast<core::TDuration>(remaining)) !=
            comm::EReceiveResult::kReceived) {
            return false;
        }
        if (received.frame.id == responseId_ && received.frame.dlc > 0U) {
            frame = received.frame;
            return true;
        }
    }
}

}  // namespace cvc::diagnostics
