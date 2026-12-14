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
#include "diagnostics/initiated_bit.hpp"
#include "diagnostics/iso_tp.hpp"
#include "shared_buffer/clear_faults_request.hpp"
#include "shared_buffer/event_writer.hpp"

namespace cvc::diagnostics {

// Answers a diagnostic tool on the CAN bus: OBD-II services 03 (read stored DTCs) and 04 (clear them, and
// publish a clear request for every component that owns faults, ADR 0022), over ISO-TP, without waiting in the cycle
// (ADR 0014), and UDS service 31 (RoutineControl) to run the self-test of a unit (ADR 0016). Runs right after the
// receive dispatcher.
class CDiagnosticServer final : public core::ITask {
public:
    static constexpr comm::TMessageId kRequestId = 0x7E5U;    // [SW_DIAG_006]
    static constexpr comm::TMessageId kResponseId = 0x7EDU;   // [SW_DIAG_006]
    static constexpr std::uint8_t kServiceReadDtcs = 0x03U;   // [SW_DIAG_006]
    static constexpr std::uint8_t kServiceClearDtcs = 0x04U;  // [SW_DIAG_007]
    static constexpr std::uint8_t kPositiveResponseOffset = 0x40U;
    static constexpr std::uint8_t kNegativeResponse = 0x7FU;       // [SW_DIAG_009]
    static constexpr std::uint8_t kServiceNotSupported = 0x11U;    // [SW_DIAG_009]
    static constexpr std::uint8_t kServiceRoutineControl = 0x31U;  // [SW_DIAG_011]
    static constexpr std::uint8_t kStartRoutine = 0x01U;           // [SW_DIAG_011]
    // Routine kSelfTestRoutineBase + n runs the self-test of the unit with BitTarget n in the ICD.
    static constexpr std::uint16_t kSelfTestRoutineBase = 0x0200U;   // [SW_DIAG_011]
    static constexpr std::uint8_t kSubFunctionNotSupported = 0x12U;  // [SW_DIAG_012]
    static constexpr std::uint8_t kIncorrectLength = 0x13U;          // [SW_DIAG_012]
    static constexpr std::uint8_t kBusyRepeatRequest = 0x21U;        // [SW_DIAG_012]
    static constexpr std::uint8_t kRequestOutOfRange = 0x31U;        // [SW_DIAG_012]
    static constexpr std::uint8_t kResponsePending = 0x78U;          // [SW_DIAG_011]
    // The routine status record of a finished self-test.
    static constexpr std::uint8_t kSelfTestPassed = 0x00U;                           // [SW_DIAG_011]
    static constexpr std::uint8_t kSelfTestFailed = 0x01U;                           // [SW_DIAG_011]
    static constexpr std::uint8_t kSelfTestNoResponse = 0x02U;                       // [SW_DIAG_011]
    static constexpr core::TDuration kFlowControlTimeout = std::chrono::seconds(1);  // [SW_DIAG_008] N_Bs
    static constexpr std::size_t kMaxConsecutiveFramesPerCycle = 8U;                 // [SW_DIAG_008]

    // clearRequestsWriter: where service 04 publishes the request to clear every fault (SW_DIAG_007).
    CDiagnosticServer(core::IClock& clock, comm::CCanRxDispatcher& dispatcher, comm::ICanBus& bus,
                      comm::CInterfaceStatus& interfaceStatus, CDtcStore& store,
                      shared_buffer::CEventWriter<shared_buffer::SClearFaultsRequest> clearRequestsWriter) noexcept;

    CDiagnosticServer(const CDiagnosticServer&) = delete;
    CDiagnosticServer& operator=(const CDiagnosticServer&) = delete;
    CDiagnosticServer(CDiagnosticServer&&) = delete;
    CDiagnosticServer& operator=(CDiagnosticServer&&) = delete;
    ~CDiagnosticServer() override = default;

    // Sets what runs the self-tests of service 31; call before the first step(). Without it, service 31 is
    // not supported.
    // [SW_DIAG_011]
    [[nodiscard]]
    bool setInitiatedBit(IInitiatedBit& initiatedBit) noexcept;

    // Registers kRequestId with the dispatcher (the first time) and resets the server (ADR 0020).
    [[nodiscard]]
    bool init() noexcept override;

    // [SW_DIAG_006] [SW_DIAG_007] [SW_DIAG_008] [SW_DIAG_009] [SW_DIAG_010] [SW_DIAG_011] [SW_DIAG_012]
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
    void handleRoutineControl(std::size_t length, const comm::SCanFrame& frame, core::TTimePoint now) noexcept;
    void answerSelfTest(core::TTimePoint now) noexcept;
    void negativeResponse(std::uint8_t service, std::uint8_t code, core::TTimePoint now) noexcept;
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
    shared_buffer::CEventWriter<shared_buffer::SClearFaultsRequest> clearRequestsWriter_;
    IInitiatedBit* initiatedBit_ = nullptr;
    bool selfTestPending_ = false;  // A self-test was started and its final response is not sent yet.
    std::uint16_t pendingRoutine_ = 0U;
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
