#pragma once

#include <cstdint>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/e2e_receiver.hpp"
#include "core/clock.hpp"
#include "core/task.hpp"

namespace cvc::managers {

// The part every manager shares (ADR 0002). step() runs a fixed sequence each cycle and calls the
// unit-specific hooks; a derived manager implements only the hooks.
class CManagerBase : public core::ITask {
public:
    CManagerBase(core::IClock& clock, comm::CCanRxDispatcher& dispatcher, comm::TMessageId statusId) noexcept;

    CManagerBase(const CManagerBase&) = delete;
    CManagerBase& operator=(const CManagerBase&) = delete;
    CManagerBase(CManagerBase&&) = delete;
    CManagerBase& operator=(CManagerBase&&) = delete;
    ~CManagerBase() override = default;

    // Call before the first step(), and again to reset a stopped manager (ADR 0009).
    // [SW_MGR_002] [SW_MGR_007]
    [[nodiscard]]
    bool init() noexcept;

    // [SW_MGR_001] [SW_MGR_003] [SW_MGR_004] [SW_MGR_005] [SW_MGR_006] [SW_MGR_008]
    void step() noexcept final;

    // [SW_MGR_005] [SW_MGR_006]
    [[nodiscard]]
    bool isUnitSilent() const noexcept;

    // [SW_MGR_003]
    [[nodiscard]]
    std::uint64_t corruptedMessages() const noexcept;

    // [SW_MGR_003]
    [[nodiscard]]
    std::uint64_t repeatedMessages() const noexcept;

    // [SW_MGR_004]
    [[nodiscard]]
    std::uint64_t lostMessages() const noexcept;

protected:
    [[nodiscard]]
    core::IClock& clock() const noexcept {
        return clock_;
    }

private:
    // Brings the unit-specific part to its initial state; returns false if it cannot.
    [[nodiscard]]
    virtual bool onInit() noexcept = 0;

    // Called with the payload of every accepted status message, in the order received.
    virtual void onMessage(const comm::TPayload& payload) noexcept = 0;

    // Called once per cycle, after all messages of the cycle and the silence check.
    virtual void onCycle() noexcept = 0;

    void handleFrame(const comm::SReceivedFrame& received) noexcept;

    core::IClock& clock_;
    comm::CCanRxDispatcher& dispatcher_;
    const comm::TMessageId statusId_;
    comm::CE2eReceiver e2e_;

    bool registered_ = false;
    bool initialized_ = false;
    bool hasAcceptedMessage_ = false;
    bool unitSilent_ = false;
    core::TTimePoint initTime_{};
    core::TTimePoint lastAcceptedTime_{};
    std::uint64_t corrupted_ = 0U;
    std::uint64_t repeated_ = 0U;
    std::uint64_t lost_ = 0U;
};

}  // namespace cvc::managers
