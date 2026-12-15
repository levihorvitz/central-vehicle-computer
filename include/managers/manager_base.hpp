#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/e2e_receiver.hpp"
#include "core/clock.hpp"
#include "core/task.hpp"
#include "faults/bit_status.hpp"
#include "faults/fault_debouncer.hpp"
#include "faults/fault_severity.hpp"
#include "faults/unit_fault_severities.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/event_reader.hpp"
#include "shared_buffer/status_writer.hpp"
#include "shared_buffer/unit_faults.hpp"

namespace cvc::managers {

// The part every manager shares (ADR 0002). step() runs a fixed sequence each cycle and calls the
// unit-specific hooks; a derived manager implements only the hooks.
class CManagerBase : public core::ITask {
public:
    // [SW_MGR_009]
    static constexpr std::size_t kMaxUnitFaults = 8U;
    static_assert(kMaxUnitFaults == faults::SUnitFaultSeverities::kMaxFaults, "one severity for each fault");

    // clearRequestsReader: the clear requests of a diagnostic tool (SW_MGR_012). unitFaultCount: the number of
    // faults in the manager's fault table; the condition of fault i comes from isFaultConditionPresent(i).
    // [SW_MGR_009] [SW_MGR_010] [SW_MGR_012]
    CManagerBase(core::IClock& clock, comm::CCanRxDispatcher& dispatcher, comm::TMessageId statusId,
                 shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter,
                 shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader,
                 std::size_t unitFaultCount) noexcept;

    CManagerBase(const CManagerBase&) = delete;
    CManagerBase& operator=(const CManagerBase&) = delete;
    CManagerBase(CManagerBase&&) = delete;
    CManagerBase& operator=(CManagerBase&&) = delete;
    ~CManagerBase() override = default;

    // Sets the severity of the silence fault, of the self-test fault and of each fault of the fault table,
    // from the fault configuration (ADR 0023). Call before init(); fails once the manager is initialised.
    // [SW_MGR_009] [SW_MGR_010] [SW_MGR_011]
    [[nodiscard]]
    bool setFaultSeverities(const faults::SUnitFaultSeverities& severities) noexcept;

    // Call before the first step(), and again to reset a stopped manager (ADR 0020). Fails if the fault
    // severities were not set, or the clear requests reader is not connected (ADR 0022, ADR 0023).
    // [SW_MGR_002] [SW_MGR_007]
    [[nodiscard]]
    bool init() noexcept final;

    // [SW_MGR_001] [SW_MGR_003] [SW_MGR_004] [SW_MGR_005] [SW_MGR_006] [SW_MGR_008] [SW_MGR_009] [SW_MGR_010]
    // [SW_MGR_011] [SW_MGR_012]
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

    // Whether a status message was accepted since init(): one that passed the DLC and E2E checks and was
    // passed to onMessage().
    [[nodiscard]]
    bool hasAcceptedMessage() const noexcept {
        return hasAcceptedMessage_;
    }

    // Passes the self-test status carried by an accepted status message, of the power-on or of an initiated
    // self-test (ADR 0012, ADR 0016); call from onMessage().
    // [SW_MGR_011]
    void reportBitStatus(faults::EBitStatus status) noexcept;

private:
    // Brings the unit-specific part to its initial state; returns false if it cannot.
    [[nodiscard]]
    virtual bool onInit() noexcept = 0;

    // Called with the payload of every accepted status message, in the order received.
    virtual void onMessage(const comm::TPayload& payload) noexcept = 0;

    // Called once per cycle, after all messages of the cycle and the silence check.
    virtual void onCycle() noexcept = 0;

    // Whether the condition of fault i of the fault table is present now; called once per cycle for each
    // fault, after onCycle().
    [[nodiscard]]
    virtual bool isFaultConditionPresent(std::size_t fault) const noexcept = 0;

    void handleFrame(const comm::SReceivedFrame& received) noexcept;

    void updateFaults() noexcept;

    void resetFaults() noexcept;

    core::IClock& clock_;
    comm::CCanRxDispatcher& dispatcher_;
    const comm::TMessageId statusId_;
    comm::CE2eReceiver e2e_;
    shared_buffer::CStatusWriter<shared_buffer::SUnitFaults> faultsWriter_;
    shared_buffer::CEventReader<shared_buffer::SClearFaultsRequest> clearRequestsReader_;
    const std::size_t unitFaultCount_;
    faults::SUnitFaultSeverities severities_{};
    bool severitiesSet_ = false;
    faults::CFaultDebouncer silenceFault_;
    faults::CFaultDebouncer selfTestFault_;
    faults::EBitStatus bitStatus_ = faults::EBitStatus::kRunning;
    bool powerOnBitPassed_ = false;
    std::array<faults::CFaultDebouncer, kMaxUnitFaults> unitFaults_{};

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
