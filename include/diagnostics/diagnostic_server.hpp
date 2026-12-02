#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/interface_status.hpp"
#include "core/clock.hpp"
#include "core/task.hpp"
#include "diagnostics/dtc_store.hpp"
#include "diagnostics/iso_tp.hpp"
#include "faults/fault_clearable.hpp"

namespace cvc::diagnostics {

// Answers a diagnostic tool on the CAN bus: OBD-II services 03 (read stored DTCs) and 04 (clear them, and
// every fault), over ISO-TP, without waiting in the cycle (ADR 0014). Runs right after the receive dispatcher.
class CDiagnosticServer final : public core::ITask {
public:
    static constexpr comm::TMessageId kRequestId = 0x7E5U;    // [SW_DIAG_006]
    static constexpr comm::TMessageId kResponseId = 0x7EDU;   // [SW_DIAG_006]
    static constexpr std::uint8_t kServiceReadDtcs = 0x03U;   // [SW_DIAG_006]
    static constexpr std::uint8_t kServiceClearDtcs = 0x04U;  // [SW_DIAG_007]
    static constexpr std::uint8_t kPositiveResponseOffset = 0x40U;
    static constexpr std::uint8_t kNegativeResponse = 0x7FU;                         // [SW_DIAG_009]
    static constexpr std::uint8_t kServiceNotSupported = 0x11U;                      // [SW_DIAG_009]
    static constexpr core::TDuration kFlowControlTimeout = std::chrono::seconds(1);  // [SW_DIAG_008] N_Bs
    static constexpr std::size_t kMaxConsecutiveFramesPerCycle = 8U;                 // [SW_DIAG_008]
    static constexpr std::size_t kMaxClearables = 16U;                               // [SW_DIAG_007]

    CDiagnosticServer(core::IClock& clock, comm::CCanRxDispatcher& dispatcher, comm::ICanBus& bus,
                      comm::CInterfaceStatus& interfaceStatus, CDtcStore& store) noexcept;

    CDiagnosticServer(const CDiagnosticServer&) = delete;
    CDiagnosticServer& operator=(const CDiagnosticServer&) = delete;
    CDiagnosticServer(CDiagnosticServer&&) = delete;
    CDiagnosticServer& operator=(CDiagnosticServer&&) = delete;
    ~CDiagnosticServer() override = default;

    // Adds a component whose faults service 04 clears; call before the first step().
    // [SW_DIAG_007]
    [[nodiscard]]
    bool addClearable(faults::IFaultClearable& clearable) noexcept;

    // Registers kRequestId with the dispatcher (the first time) and resets the server (ADR 0009).
    [[nodiscard]]
    bool init() noexcept;

    // [SW_DIAG_006] [SW_DIAG_007] [SW_DIAG_008] [SW_DIAG_009] [SW_DIAG_010]
    void step() noexcept override;

    // Responses not completed: a send failed, or the tool sent no flow control in time.
    [[nodiscard]]
    std::uint64_t abortedResponses() const noexcept;

private:
    enum class EState : std::uint8_t {
        kIdle,
        kWaitingForFlowControl,
        kSendingConsecutiveFrames,
    };

    void handleFrame(const comm::SCanFrame& frame, core::TTimePoint now) noexcept;
    void handleRequest(const comm::SCanFrame& frame, core::TTimePoint now) noexcept;
    void handleFlowControl(const comm::SCanFrame& frame, core::TTimePoint now) noexcept;
    void startResponse(std::size_t length, core::TTimePoint now) noexcept;
    void sendConsecutiveFrames(core::TTimePoint now) noexcept;
    [[nodiscard]]
    bool send(const comm::SCanFrame& frame) noexcept;
    void abort() noexcept;

    core::IClock& clock_;
    comm::CCanRxDispatcher& dispatcher_;
    comm::ICanBus& bus_;
    comm::CInterfaceStatus& interfaceStatus_;
    CDtcStore& store_;
    std::array<faults::IFaultClearable*, kMaxClearables> clearables_{};
    std::size_t clearableCount_ = 0U;
    bool registered_ = false;
    bool started_ = false;

    std::array<std::uint8_t, 2U + 2U * SDtcSnapshot::kCapacity> response_{};
    std::size_t responseLength_ = 0U;
    std::size_t sent_ = 0U;             // Bytes of response_ sent so far.
    std::uint8_t sequenceNumber_ = 0U;  // Of the next consecutive frame.
    std::uint8_t blockSize_ = 0U;       // From the last flow control; 0 means no limit.
    std::size_t framesInBlock_ = 0U;
    core::TDuration separationTime_{};  // STmin from the last flow control.
    core::TTimePoint lastFrameTime_{};
    core::TTimePoint flowControlDeadline_{};
    EState state_ = EState::kIdle;
    std::uint64_t aborted_ = 0U;
};

}  // namespace cvc::diagnostics
