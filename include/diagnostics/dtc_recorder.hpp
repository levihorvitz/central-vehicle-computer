#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "core/task.hpp"
#include "diagnostics/dtc.hpp"
#include "diagnostics/dtc_sink.hpp"
#include "diagnostics/dtc_store.hpp"
#include "diagnostics/wall_clock.hpp"
#include "shared_buffer/status_entry.hpp"
#include "shared_buffer/unit_faults.hpp"

namespace cvc::diagnostics {

// The DTC of each fault of one unit, as published in its SUnitFaults; kNoDtc for a fault without one.
struct SUnitDtcs {
    static constexpr std::size_t kMaxFaults = 8U;  // As CManagerBase::kMaxUnitFaults.

    TDtcCode silence = kNoDtc;
    TDtcCode powerOnBit = kNoDtc;
    std::array<TDtcCode, kMaxFaults> faults{};  // faults[i] for bit i of SUnitFaults::activeFaults.
};

// Stores the DTC of every fault in the cycle in which it becomes active, and hands the stored DTCs over
// to be made persistent whenever they change. Runs last in the cycle, after every fault is published.
class CDtcRecorder final : public core::ITask {
public:
    static constexpr std::size_t kMaxUnits = 8U;  // [SW_DIAG_001]

    CDtcRecorder(const IWallClock& wallClock, CDtcStore& store, IDtcSink& sink) noexcept;

    CDtcRecorder(const CDtcRecorder&) = delete;
    CDtcRecorder& operator=(const CDtcRecorder&) = delete;
    CDtcRecorder(CDtcRecorder&&) = delete;
    CDtcRecorder& operator=(CDtcRecorder&&) = delete;
    ~CDtcRecorder() override = default;

    // Adds the published faults of one unit and their DTCs; call before the first step(). Returns false
    // without side effects when kMaxUnits units are already added or a step has run.
    // [SW_DIAG_001]
    [[nodiscard]]
    bool addUnit(const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>& faults, const SUnitDtcs& dtcs) noexcept;

    // [SW_DIAG_002] [SW_DIAG_004] [SW_DIAG_010]
    void step() noexcept override;

private:
    struct SUnit {
        const shared_buffer::CStatusEntry<shared_buffer::SUnitFaults>* faults = nullptr;
        SUnitDtcs dtcs{};
        shared_buffer::SUnitFaults previous{};  // As published in the previous cycle.
    };

    void record(TDtcCode code, bool wasActive, bool isActive, std::int64_t nowUtcMs) noexcept;

    const IWallClock& wallClock_;
    CDtcStore& store_;
    IDtcSink& sink_;
    std::array<SUnit, kMaxUnits> units_{};
    std::size_t unitCount_ = 0U;
    std::uint64_t offeredVersion_ = 0U;
    bool hasOffered_ = false;
    bool started_ = false;
};

}  // namespace cvc::diagnostics
