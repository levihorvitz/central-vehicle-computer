#pragma once

#include <array>
#include <cstddef>
#include <optional>

#include "comm/can_bus.hpp"
#include "comm/interface_status.hpp"
#include "comm/message_codec.hpp"
#include "comm/message_sender.hpp"
#include "core/clock.hpp"
#include "core/task.hpp"
#include "diagnostics/initiated_bit.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"

namespace cvc::diagnostics {

// Runs the initiated self-test of one unit at a time (SYS_DIAG_003, ADR 0016). It sends BIT_REQUEST every
// cycle, naming the unit to test until the unit reports its self-test Running, and None otherwise. The result
// is the status the unit reports when it is no longer Running; no Running, or no end, within kTimeout is
// no response. Runs after every manager in the cycle, so it reads the self-test status of the same cycle.
class CInitiatedBitRunner final : public core::ITask, public IInitiatedBit {
public:
    static constexpr std::size_t kMaxUnits = 8U;  // [SW_IBIT_005]
    // A result within 1 s of the request (SYS_DIAG_003), with a cycle for the diagnostic server to answer
    // and the 20 ms of the bus. [SW_IBIT_003]
    static constexpr core::TDuration kTimeout = std::chrono::milliseconds(900);

    CInitiatedBitRunner(core::IClock& clock, comm::ICanBus& bus, comm::CInterfaceStatus& interfaceStatus) noexcept;

    CInitiatedBitRunner(const CInitiatedBitRunner&) = delete;
    CInitiatedBitRunner& operator=(const CInitiatedBitRunner&) = delete;
    CInitiatedBitRunner(CInitiatedBitRunner&&) = delete;
    CInitiatedBitRunner& operator=(CInitiatedBitRunner&&) = delete;
    ~CInitiatedBitRunner() override = default;

    // Adds a unit that can be tested, with the published faults that carry its self-test status; call before
    // the first step(). Returns false without side effects for kNone, a unit already added, kMaxUnits units
    // already added, or after a step has run.
    // [SW_IBIT_005]
    [[nodiscard]]
    bool addUnit(comm::EBitTarget unit,
                 const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faultsReader) noexcept;

    // Call before the first step(), and again to restart (ADR 0020): a running self-test is dropped.
    [[nodiscard]]
    bool init() noexcept override;

    // [SW_IBIT_001]
    [[nodiscard]]
    EInitiatedBitStart start(comm::EBitTarget unit) noexcept override;

    // [SW_IBIT_002] [SW_IBIT_003]
    [[nodiscard]]
    bool takeResult(EInitiatedBitResult& result) noexcept override;

    // [SW_IBIT_001] [SW_IBIT_002] [SW_IBIT_003] [SW_IBIT_004]
    void step() noexcept override;

    // [SW_IBIT_004]
    [[nodiscard]]
    std::uint64_t failedSends() const noexcept;

private:
    enum class EPhase : std::uint8_t {
        kIdle,
        kRequested,  // BIT_REQUEST names the unit; waiting for it to report Running.
        kRunning,    // The unit reports Running; waiting for the end.
        kDone,       // The result waits for takeResult().
    };

    struct SUnit {
        comm::EBitTarget unit = comm::EBitTarget::kNone;
        const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>* faultsReader = nullptr;
    };

    [[nodiscard]]
    const SUnit* find(comm::EBitTarget unit) const noexcept;
    [[nodiscard]]
    std::optional<faults::EBitStatus> bitStatus() const noexcept;
    void finish(EInitiatedBitResult result) noexcept;

    core::IClock& clock_;
    comm::CMessageSender<comm::SBitRequest> sender_;
    std::array<SUnit, kMaxUnits> units_{};
    std::size_t unitCount_ = 0U;
    const SUnit* testing_ = nullptr;
    EPhase phase_ = EPhase::kIdle;
    core::TTimePoint startTime_{};
    EInitiatedBitResult result_ = EInitiatedBitResult::kNoResponse;
    bool initialized_ = false;
    bool started_ = false;
};

}  // namespace cvc::diagnostics
