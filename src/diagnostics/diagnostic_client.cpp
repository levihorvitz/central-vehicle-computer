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

    const std::uint8_t service = request[0];
    comm::SCanFrame received;
    TDeadline deadline = std::chrono::steady_clock::now() + kResponseTimeout;
    while (true) {
        if (!receiveAnswer(received, service, deadline)) {
            return ERequestResult::kTimeout;
        }
        if (!isResponsePending(received)) {
            break;
        }
        // The final response follows (ISO 14229-1, NRC 0x78).
        deadline = std::chrono::steady_clock::now() + kPendingResponseTimeout;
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
        if (!receiveResponseFrame(received, std::chrono::steady_clock::now() + kResponseTimeout)) {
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

// ISO 14229-1 and ISO 15031-5 match an answer to its request by the service: the positive response is the
// service + 0x40, the negative one 7F <service>. Other testers' answers come on the same identifier: on the
// vehicle, the drive logger polls the same engine control unit with service 01.
bool CDiagnosticClient::answers(const comm::SCanFrame& frame, std::uint8_t service) noexcept {
    std::size_t first = 0U;  // Where the message starts in the frame.
    switch (iso_tp::frameType(frame)) {
        case EFrameType::kSingle:
            first = 1U;
            break;
        case EFrameType::kFirst:
            first = 2U;
            break;
        case EFrameType::kConsecutive:
        case EFrameType::kFlowControl:
        case EFrameType::kInvalid:
            return false;
    }
    const std::uint8_t responseService = frame.data[first];
    return responseService == static_cast<std::uint8_t>(service + kPositiveResponseOffset) ||
           (responseService == kNegativeResponse && frame.data[first + 1U] == service);
}

// A single frame 7F <service> 78: the server needs more time and sends the final response later.
bool CDiagnosticClient::isResponsePending(const comm::SCanFrame& frame) noexcept {
    return iso_tp::frameType(frame) == EFrameType::kSingle && (frame.data[0] & 0x0FU) == 3U &&
           frame.data[1] == kNegativeResponse && frame.data[3] == kResponsePending;
}

// Answers to other testers do not extend the wait: the deadline holds for the whole wait.
bool CDiagnosticClient::receiveAnswer(comm::SCanFrame& frame, std::uint8_t service, TDeadline deadline) noexcept {
    while (receiveResponseFrame(frame, deadline)) {
        if (answers(frame, service)) {
            return true;
        }
    }
    return false;
}

// Other units keep sending while the tool waits, so the timeout is a deadline for the whole wait.
bool CDiagnosticClient::receiveResponseFrame(comm::SCanFrame& frame, TDeadline deadline) noexcept {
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
