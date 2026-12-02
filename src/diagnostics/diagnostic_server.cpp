#include "diagnostics/diagnostic_server.hpp"

#include <algorithm>
#include <chrono>

namespace cvc::diagnostics {

using iso_tp::EFlowStatus;
using iso_tp::EFrameType;

namespace {

// STmin of a flow control frame (ISO 15765-2): 0x00-0x7F milliseconds, 0xF1-0xF9 100-900 microseconds;
// reserved values count as the longest, 127 ms.
[[nodiscard]]
core::TDuration separationTime(std::uint8_t value) noexcept {
    if (value <= 0x7FU) {
        return std::chrono::milliseconds(value);
    }
    if (value >= 0xF1U && value <= 0xF9U) {
        return std::chrono::microseconds(100 * (value - 0xF0U));
    }
    return std::chrono::milliseconds(0x7F);
}

}  // namespace

CDiagnosticServer::CDiagnosticServer(core::IClock& clock, comm::CCanRxDispatcher& dispatcher, comm::ICanBus& bus,
                                     comm::CInterfaceStatus& interfaceStatus, CDtcStore& store) noexcept
    : clock_(clock), dispatcher_(dispatcher), bus_(bus), interfaceStatus_(interfaceStatus), store_(store) {}

bool CDiagnosticServer::addClearable(faults::IFaultClearable& clearable) noexcept {
    if (started_ || clearableCount_ == kMaxClearables) {
        return false;
    }
    clearables_[clearableCount_] = &clearable;
    ++clearableCount_;
    return true;
}

bool CDiagnosticServer::setInitiatedBit(IInitiatedBit& initiatedBit) noexcept {
    if (started_) {
        return false;
    }
    initiatedBit_ = &initiatedBit;
    return true;
}

bool CDiagnosticServer::init() noexcept {
    if (!registered_) {
        if (!dispatcher_.registerId(kRequestId)) {
            return false;
        }
        registered_ = true;
    }
    state_ = EState::kIdle;
    aborted_ = 0U;
    selfTestPending_ = false;
    return true;
}

void CDiagnosticServer::step() noexcept {
    started_ = true;
    const core::TTimePoint now = clock_.now();

    // Before the new requests, so that a new self-test request cannot take the result of the one pending.
    answerSelfTest(now);

    comm::SReceivedFrame received{};
    while (dispatcher_.tryTake(kRequestId, received)) {
        handleFrame(received.frame, now);
    }

    if (state_ == EState::kWaitingForFlowControl && now >= flowControlDeadline_) {
        abort();  // N_Bs timeout (SW_DIAG_008).
    }
    if (state_ == EState::kSendingConsecutiveFrames) {
        sendConsecutiveFrames(now);
    }
}

std::uint64_t CDiagnosticServer::abortedResponses() const noexcept {
    return aborted_;
}

void CDiagnosticServer::handleFrame(const comm::SCanFrame& frame, core::TTimePoint now) noexcept {
    switch (iso_tp::frameType(frame)) {
        case EFrameType::kSingle:
            if (state_ == EState::kIdle) {
                handleRequest(frame, now);
            }
            return;
        case EFrameType::kFlowControl:
            if (state_ == EState::kWaitingForFlowControl) {
                handleFlowControl(frame, now);
            }
            return;
        case EFrameType::kFirst:
        case EFrameType::kConsecutive:
        case EFrameType::kInvalid:
            return;  // Every supported request fits in a single frame.
    }
}

void CDiagnosticServer::handleRequest(const comm::SCanFrame& frame, core::TTimePoint now) noexcept {
    const std::size_t length = frame.data[0] & 0x0FU;
    if (length == 0U || length > iso_tp::kSingleFrameMaxData || length + 1U > frame.dlc) {
        return;
    }
    const std::uint8_t service = frame.data[1];

    if (service == kServiceReadDtcs) {
        const SDtcSnapshot& stored = store_.snapshot();
        response_[0] = static_cast<std::uint8_t>(kServiceReadDtcs + kPositiveResponseOffset);
        response_[1] = static_cast<std::uint8_t>(stored.count);
        for (std::size_t i = 0U; i < stored.count; ++i) {
            response_[2U + 2U * i] = static_cast<std::uint8_t>(stored.records[i].code >> 8U);
            response_[3U + 2U * i] = static_cast<std::uint8_t>(stored.records[i].code & 0xFFU);
        }
        startResponse(2U + 2U * stored.count, now);
        return;
    }
    if (service == kServiceClearDtcs) {
        store_.clear();
        for (std::size_t i = 0U; i < clearableCount_; ++i) {
            clearables_[i]->clearFaults();
        }
        response_[0] = static_cast<std::uint8_t>(kServiceClearDtcs + kPositiveResponseOffset);
        startResponse(1U, now);
        return;
    }
    if (service == kServiceRoutineControl && initiatedBit_ != nullptr) {
        handleRoutineControl(length, frame, now);
        return;
    }
    negativeResponse(service, kServiceNotSupported, now);
}

// Request 31 01 <routine high> <routine low>. A started self-test is answered at once with response pending
// (7F 31 78), then with 71 01 <routine> <status> when it ends (ISO 14229-1).
void CDiagnosticServer::handleRoutineControl(std::size_t length, const comm::SCanFrame& frame,
                                             core::TTimePoint now) noexcept {
    if (length != 4U) {
        negativeResponse(kServiceRoutineControl, kIncorrectLength, now);
        return;
    }
    if (frame.data[2] != kStartRoutine) {
        negativeResponse(kServiceRoutineControl, kSubFunctionNotSupported, now);
        return;
    }
    const auto routine = static_cast<std::uint16_t>((frame.data[3] << 8U) | frame.data[4]);
    if (selfTestPending_) {
        negativeResponse(kServiceRoutineControl, kBusyRepeatRequest, now);
        return;
    }
    const unsigned int unit = routine - kSelfTestRoutineBase;
    if (routine <= kSelfTestRoutineBase || unit > static_cast<unsigned int>(comm::EBitTarget::kAirConditioning)) {
        negativeResponse(kServiceRoutineControl, kRequestOutOfRange, now);
        return;
    }
    switch (initiatedBit_->start(static_cast<comm::EBitTarget>(unit))) {
        case EInitiatedBitStart::kStarted:
            selfTestPending_ = true;
            pendingRoutine_ = routine;
            negativeResponse(kServiceRoutineControl, kResponsePending, now);
            return;
        case EInitiatedBitStart::kBusy:
            negativeResponse(kServiceRoutineControl, kBusyRepeatRequest, now);
            return;
        case EInitiatedBitStart::kUnknownUnit:
            negativeResponse(kServiceRoutineControl, kRequestOutOfRange, now);
            return;
    }
}

// The final response waits while another response is still being sent; the result stays with the runner.
void CDiagnosticServer::answerSelfTest(core::TTimePoint now) noexcept {
    EInitiatedBitResult result = EInitiatedBitResult::kNoResponse;
    if (!selfTestPending_ || state_ != EState::kIdle || !initiatedBit_->takeResult(result)) {
        return;
    }
    selfTestPending_ = false;
    response_[0] = static_cast<std::uint8_t>(kServiceRoutineControl + kPositiveResponseOffset);
    response_[1] = kStartRoutine;
    response_[2] = static_cast<std::uint8_t>(pendingRoutine_ >> 8U);
    response_[3] = static_cast<std::uint8_t>(pendingRoutine_ & 0xFFU);
    switch (result) {
        case EInitiatedBitResult::kPassed:
            response_[4] = kSelfTestPassed;
            break;
        case EInitiatedBitResult::kFailed:
            response_[4] = kSelfTestFailed;
            break;
        case EInitiatedBitResult::kNoResponse:
            response_[4] = kSelfTestNoResponse;
            break;
    }
    startResponse(5U, now);
}

void CDiagnosticServer::negativeResponse(std::uint8_t service, std::uint8_t code, core::TTimePoint now) noexcept {
    response_[0] = kNegativeResponse;
    response_[1] = service;
    response_[2] = code;
    startResponse(3U, now);
}

void CDiagnosticServer::startResponse(std::size_t length, core::TTimePoint now) noexcept {
    responseLength_ = length;
    if (length <= iso_tp::kSingleFrameMaxData) {
        comm::SCanFrame frame = iso_tp::paddedFrame(kResponseId);
        frame.data[0] = static_cast<std::uint8_t>(length);
        std::copy(response_.begin(), response_.begin() + static_cast<std::ptrdiff_t>(length), frame.data.begin() + 1);
        if (!send(frame)) {
            ++aborted_;
        }
        return;
    }

    comm::SCanFrame frame = iso_tp::paddedFrame(kResponseId);
    frame.data[0] = static_cast<std::uint8_t>(0x10U | (length >> 8U));
    frame.data[1] = static_cast<std::uint8_t>(length & 0xFFU);
    std::copy(response_.begin(), response_.begin() + iso_tp::kFirstFrameData, frame.data.begin() + 2);
    if (!send(frame)) {
        ++aborted_;
        return;
    }
    sent_ = iso_tp::kFirstFrameData;
    sequenceNumber_ = 1U;
    flowControlDeadline_ = now + kFlowControlTimeout;
    state_ = EState::kWaitingForFlowControl;
}

void CDiagnosticServer::handleFlowControl(const comm::SCanFrame& frame, core::TTimePoint now) noexcept {
    switch (static_cast<EFlowStatus>(frame.data[0] & 0x0FU)) {
        case EFlowStatus::kContinueToSend:
            blockSize_ = frame.data[1];
            separationTime_ = separationTime(frame.data[2]);
            framesInBlock_ = 0U;
            lastFrameTime_ = now - separationTime_;  // The first consecutive frame may go at once.
            state_ = EState::kSendingConsecutiveFrames;
            return;
        case EFlowStatus::kWait:
            flowControlDeadline_ = now + kFlowControlTimeout;
            return;
        case EFlowStatus::kOverflow:
        default:
            abort();
            return;
    }
}

// At most kMaxConsecutiveFramesPerCycle per cycle, and with a separation time at most one per cycle, so
// sending never waits inside the cycle (SW_DIAG_010).
void CDiagnosticServer::sendConsecutiveFrames(core::TTimePoint now) noexcept {
    const std::size_t maxFrames = separationTime_ == core::TDuration::zero() ? kMaxConsecutiveFramesPerCycle : 1U;
    for (std::size_t count = 0U; count < maxFrames && sent_ < responseLength_; ++count) {
        if (now - lastFrameTime_ < separationTime_) {
            return;
        }
        comm::SCanFrame frame = iso_tp::paddedFrame(kResponseId);
        frame.data[0] = static_cast<std::uint8_t>(0x20U | sequenceNumber_);
        const std::size_t chunk = std::min(iso_tp::kConsecutiveFrameData, responseLength_ - sent_);
        std::copy(response_.begin() + static_cast<std::ptrdiff_t>(sent_),
                  response_.begin() + static_cast<std::ptrdiff_t>(sent_ + chunk), frame.data.begin() + 1);
        if (!send(frame)) {
            abort();
            return;
        }
        sent_ += chunk;
        sequenceNumber_ = static_cast<std::uint8_t>((sequenceNumber_ + 1U) & 0x0FU);
        lastFrameTime_ = now;
        ++framesInBlock_;
        if (sent_ < responseLength_ && blockSize_ != 0U && framesInBlock_ == blockSize_) {
            flowControlDeadline_ = now + kFlowControlTimeout;
            state_ = EState::kWaitingForFlowControl;
            return;
        }
    }
    if (sent_ >= responseLength_) {
        state_ = EState::kIdle;
    }
}

bool CDiagnosticServer::send(const comm::SCanFrame& frame) noexcept {
    const comm::ESendResult result = bus_.send(frame);
    if (result == comm::ESendResult::kInterfaceLost) {
        interfaceStatus_.markLost();
    }
    return result == comm::ESendResult::kAccepted;
}

void CDiagnosticServer::abort() noexcept {
    ++aborted_;
    state_ = EState::kIdle;
}

}  // namespace cvc::diagnostics
