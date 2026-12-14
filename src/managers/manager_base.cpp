#include <cassert>
#include <cstdint>
#include <utility>

#include "app/system_config.hpp"
#include "comm/e2e.hpp"
#include "managers/manager_base.hpp"

namespace cvc::managers {

namespace {

// The E2E counter and CRC take bytes 6 and 7, so only a full frame can be checked (SW_MGR_003).
constexpr std::uint8_t kProtectedFrameDlc = static_cast<std::uint8_t>(comm::kCrcByte + 1U);

}  // namespace

CManagerBase::CManagerBase(core::IClock& clock, comm::CCanRxDispatcher& dispatcher, comm::TMessageId statusId,
                           shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
                           shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader,
                           faults::EFaultSeverity silenceSeverity, const faults::EFaultSeverity* unitFaultSeverities,
                           std::size_t unitFaultCount) noexcept
    : clock_(clock),
      dispatcher_(dispatcher),
      statusId_(statusId),
      e2e_(statusId),
      faultsWriter_(std::move(faultsWriter)),
      clearRequestsReader_(std::move(clearRequestsReader)),
      silenceSeverity_(silenceSeverity),
      unitFaultCount_(unitFaultCount) {
    for (std::size_t i = 0U; i < unitFaultCount; ++i) {
        unitFaultSeverities_[i] = unitFaultSeverities[i];
    }
}

bool CManagerBase::init() noexcept {
    initialized_ = false;
    if (!clearRequestsReader_.isConnected()) {
        return false;
    }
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
    shared_buffer::SClearFaultsRequest request{};
    while (clearRequestsReader_.tryTake(request)) {
        // So are clear requests: init() makes every fault inactive anyway.
    }
    e2e_ = comm::CE2eReceiver(statusId_);
    hasAcceptedMessage_ = false;
    unitSilent_ = false;
    initTime_ = clock_.now();
    lastAcceptedTime_ = core::TTimePoint{};
    corrupted_ = 0U;
    repeated_ = 0U;
    lost_ = 0U;
    resetFaults();
    bitStatus_ = faults::EBitStatus::kRunning;
    powerOnBitPassed_ = false;

    if (!onInit()) {
        return false;
    }
    initialized_ = true;
    return true;
}

void CManagerBase::step() noexcept {
    assert(initialized_ && "step() called before a successful init() (ADR 0020)");

    // A clear requested by a diagnostic tool takes effect before this cycle's faults are updated (SW_MGR_012).
    shared_buffer::SClearFaultsRequest request{};
    while (clearRequestsReader_.tryTake(request)) {
        resetFaults();
    }

    comm::SReceivedFrame received{};
    while (dispatcher_.tryTake(statusId_, received)) {
        handleFrame(received);
    }

    // A unit that has not reported since init() has the start-up time for its first message (SW_MGR_005).
    unitSilent_ = hasAcceptedMessage_ ? clock_.now() - lastAcceptedTime_ >= app::kUnitSilenceTime
                                      : clock_.now() - initTime_ >= app::kUnitStartupTime;

    onCycle();
    updateFaults();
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

// A Critical fault latches until the manager is initialised again or its faults are cleared
// (SW_FLT_004, SW_MGR_007, SW_MGR_012).
void CManagerBase::resetFaults() noexcept {
    silenceFault_.reset(silenceSeverity_ == faults::EFaultSeverity::kCritical);
    selfTestFault_.reset(silenceSeverity_ == faults::EFaultSeverity::kCritical);
    for (std::size_t i = 0U; i < unitFaultCount_; ++i) {
        unitFaults_[i].reset(unitFaultSeverities_[i] == faults::EFaultSeverity::kCritical);
    }
}

void CManagerBase::reportBitStatus(faults::EBitStatus status) noexcept {
    bitStatus_ = status;
    if (status == faults::EBitStatus::kPassed) {
        powerOnBitPassed_ = true;
    }
}

void CManagerBase::updateFaults() noexcept {
    const core::TTimePoint now = clock_.now();
    shared_buffer::SUnitFaults published;

    const auto addActive = [&published](faults::EFaultSeverity severity) noexcept {
        shared_buffer::addActiveSeverity(published, severity);
    };

    silenceFault_.update(unitSilent_, now);
    if (silenceFault_.isActive()) {
        published.silenceFaultActive = true;
        addActive(silenceSeverity_);
    }

    // A reporting unit whose self-test failed, or that has not passed it by the end of the start-up time.
    // A silent unit is the silence fault instead (SW_MGR_011).
    const bool startupOver = now - initTime_ >= app::kUnitStartupTime;
    const bool selfTestCondition =
        !unitSilent_ && (bitStatus_ == faults::EBitStatus::kFailed || (!powerOnBitPassed_ && startupOver));
    selfTestFault_.update(selfTestCondition, now);
    if (selfTestFault_.isActive()) {
        published.selfTestFaultActive = true;
        addActive(silenceSeverity_);
    }
    published.powerOnBitPassed = powerOnBitPassed_;
    if (hasAcceptedMessage_) {
        published.bitStatus = bitStatus_;  // For an initiated self-test (SW_MGR_013).
    }
    for (std::size_t i = 0U; i < unitFaultCount_; ++i) {
        unitFaults_[i].update(isFaultConditionPresent(i), now);
        if (unitFaults_[i].isActive()) {
            published.activeFaults |= std::uint32_t{1U} << i;
            addActive(unitFaultSeverities_[i]);
        }
    }
    faultsWriter_.publish(published);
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
