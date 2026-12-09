#include "vehicle/obd_poller.hpp"

#include <utility>

#include "diagnostics/iso_tp.hpp"

namespace cvc::vehicle {

namespace {

constexpr std::uint8_t kNegativeResponse = 0x7FU;

}  // namespace

CObdPoller::CObdPoller(core::IClock& clock, comm::CCanRxDispatcher& dispatcher, comm::ICanBus& bus,
                       shared_buffer::CStatusWriter<SVehicleValues> valuesWriter) noexcept
    : clock_(clock), dispatcher_(dispatcher), bus_(bus), valuesWriter_(std::move(valuesWriter)) {}

bool CObdPoller::init() noexcept {
    if (!registered_) {
        for (std::size_t i = 0U; i < kResponseIds; ++i) {
            if (!dispatcher_.registerId(static_cast<comm::TMessageId>(kFirstResponseId + i))) {
                return false;
            }
        }
        registered_ = true;
    }
    limiter_.reset();
    latest_.fill(std::nullopt);
    next_ = 0U;
    outstanding_.reset();
    requestsSent_ = 0U;
    timeouts_ = 0U;
    negativeResponses_ = 0U;
    failedSends_ = 0U;
    return true;
}

void CObdPoller::step() noexcept {
    const core::TTimePoint now = clock_.now();

    comm::SReceivedFrame received{};
    for (std::size_t i = 0U; i < kResponseIds; ++i) {
        while (dispatcher_.tryTake(static_cast<comm::TMessageId>(kFirstResponseId + i), received)) {
            handleResponse(received.frame, received.timestamp);
        }
    }
    if (outstanding_.has_value() && now - sentAt_ >= kResponseTimeout) {
        outstanding_.reset();
        ++timeouts_;
    }
    if (!outstanding_.has_value() && limiter_.mayRequest(now)) {
        sendNextRequest(now);
    }
    publish(now);
}

// Single frame 41 <PID> <data> for the request outstanding; 7F 01 <code> ends it without a value. Anything
// else, or an answer from a second control unit to the same request, is ignored.
void CObdPoller::handleResponse(const comm::SCanFrame& frame, core::TTimePoint now) noexcept {
    if (!outstanding_.has_value() ||
        diagnostics::iso_tp::frameType(frame) != diagnostics::iso_tp::EFrameType::kSingle) {
        return;
    }
    const std::size_t length = frame.data[0] & 0x0FU;
    const SPidInfo info = pidInfo(*outstanding_);
    if (length == 3U && frame.data[1] == kNegativeResponse && frame.data[2] == kServiceCurrentData) {
        ++negativeResponses_;
        outstanding_.reset();
        return;
    }
    if (length != 2U + info.dataBytes || length + 1U > frame.dlc ||
        frame.data[1] != kServiceCurrentData + kPositiveResponseOffset || frame.data[2] != info.pid) {
        return;
    }
    const auto index = static_cast<std::size_t>(*outstanding_);
    latest_[index] = decodePid(*outstanding_, &frame.data[3]);
    readAt_[index] = now;
    outstanding_.reset();
}

void CObdPoller::sendNextRequest(core::TTimePoint now) noexcept {
    const auto value = static_cast<EObdValue>(next_);
    next_ = (next_ + 1U) % kObdValueCount;

    comm::SCanFrame frame = diagnostics::iso_tp::paddedFrame(kRequestId);
    frame.data[0] = 0x02U;
    frame.data[1] = kServiceCurrentData;
    frame.data[2] = pidInfo(value).pid;
    // A failed send counts against the limit too: the frame may have reached the bus.
    limiter_.recordRequest(now);
    if (bus_.send(frame) != comm::ESendResult::kAccepted) {
        ++failedSends_;
        return;
    }
    ++requestsSent_;
    outstanding_ = value;
    sentAt_ = now;
}

void CObdPoller::publish(core::TTimePoint now) noexcept {
    std::array<std::optional<float>, kObdValueCount> current{};
    for (std::size_t i = 0U; i < kObdValueCount; ++i) {
        if (latest_[i].has_value() && now - readAt_[i] < kValueMaxAge) {
            current[i] = latest_[i];
        }
    }
    SVehicleValues values;
    values.vehicleSpeedKmh = current[static_cast<std::size_t>(EObdValue::kVehicleSpeed)];
    values.engineSpeedRpm = current[static_cast<std::size_t>(EObdValue::kEngineSpeed)];
    values.coolantTempDegC = current[static_cast<std::size_t>(EObdValue::kCoolantTemp)];
    values.moduleVoltageV = current[static_cast<std::size_t>(EObdValue::kModuleVoltage)];
    valuesWriter_.publish(values);
}

std::uint64_t CObdPoller::requestsSent() const noexcept {
    return requestsSent_;
}

std::uint64_t CObdPoller::timeouts() const noexcept {
    return timeouts_;
}

std::uint64_t CObdPoller::negativeResponses() const noexcept {
    return negativeResponses_;
}

std::uint64_t CObdPoller::failedSends() const noexcept {
    return failedSends_;
}

}  // namespace cvc::vehicle
