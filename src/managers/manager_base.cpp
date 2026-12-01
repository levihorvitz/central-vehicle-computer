#include <cassert>
#include <cstdint>

#include "app/system_config.hpp"
#include "comm/e2e.hpp"
#include "managers/manager_base.hpp"

namespace cvc::managers {

namespace {

// The E2E counter and CRC take bytes 6 and 7, so only a full frame can be checked (SW_MGR_003).
constexpr std::uint8_t kProtectedFrameDlc = static_cast<std::uint8_t>(comm::kCrcByte + 1U);

}  // namespace

CManagerBase::CManagerBase(core::IClock& clock, comm::CCanRxDispatcher& dispatcher, comm::TMessageId statusId) noexcept
    : clock_(clock), dispatcher_(dispatcher), statusId_(statusId), e2e_(statusId) {}

bool CManagerBase::init() noexcept {
    initialized_ = false;
    if (!registered_) {
        if (!dispatcher_.registerId(statusId_)) {
            return false;
        }
        registered_ = true;
    }

    comm::SReceivedFrame discarded{};
    while (dispatcher_.tryTake(statusId_, discarded)) {
        // Frames received before this init() belong to the previous run.
    }
    e2e_ = comm::CE2eReceiver(statusId_);
    hasAcceptedMessage_ = false;
    unitSilent_ = false;
    initTime_ = clock_.now();
    lastAcceptedTime_ = core::TTimePoint{};
    corrupted_ = 0U;
    repeated_ = 0U;
    lost_ = 0U;

    if (!onInit()) {
        return false;
    }
    initialized_ = true;
    return true;
}

void CManagerBase::step() noexcept {
    assert(initialized_ && "step() called before a successful init() (ADR 0009)");

    comm::SReceivedFrame received{};
    while (dispatcher_.tryTake(statusId_, received)) {
        handleFrame(received);
    }

    const core::TTimePoint reference = hasAcceptedMessage_ ? lastAcceptedTime_ : initTime_;
    unitSilent_ = clock_.now() - reference >= app::kUnitSilenceTime;

    onCycle();
}

bool CManagerBase::isUnitSilent() const noexcept {
    return unitSilent_;
}

std::uint64_t CManagerBase::corruptedMessages() const noexcept {
    return corrupted_;
}

std::uint64_t CManagerBase::repeatedMessages() const noexcept {
    return repeated_;
}

std::uint64_t CManagerBase::lostMessages() const noexcept {
    return lost_;
}

void CManagerBase::handleFrame(const comm::SReceivedFrame& received) noexcept {
    if (received.frame.dlc != kProtectedFrameDlc) {
        ++corrupted_;
        return;
    }

    switch (e2e_.check(received.frame.data)) {
        case comm::EE2eResult::kCorrupted:
            ++corrupted_;
            return;
        case comm::EE2eResult::kRepeated:
            ++repeated_;
            return;
        case comm::EE2eResult::kLost:
            lost_ += e2e_.lostMessages();
            break;
        case comm::EE2eResult::kOk:
            break;
    }

    hasAcceptedMessage_ = true;
    lastAcceptedTime_ = received.timestamp;
    onMessage(received.frame.data);
}

}  // namespace cvc::managers
