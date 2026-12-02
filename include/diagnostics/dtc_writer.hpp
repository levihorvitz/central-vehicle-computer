#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <thread>

#include "diagnostics/dtc_file.hpp"
#include "diagnostics/dtc_sink.hpp"
#include "diagnostics/dtc_store.hpp"

namespace cvc::diagnostics {

// Writes the stored DTCs to their file on a thread of its own, so the disk never delays a cycle
// (SW_DIAG_004, SW_DIAG_010). The logic thread hands over a snapshot with offer(), which never waits.
class CDtcWriter final : public IDtcSink {
public:
    explicit CDtcWriter(const CDtcFile& file) noexcept;

    CDtcWriter(const CDtcWriter&) = delete;
    CDtcWriter& operator=(const CDtcWriter&) = delete;
    CDtcWriter(CDtcWriter&&) = delete;
    CDtcWriter& operator=(CDtcWriter&&) = delete;
    ~CDtcWriter() override;

    // Starts the writer thread; call during initialisation. Returns false if it is already running.
    [[nodiscard]]
    bool start();

    // Writes a snapshot offered but not written yet, then stops the thread.
    void stop() noexcept;

    // Hands over a snapshot to write; replaces one not written yet. Returns false, without waiting, if the
    // writer thread holds the hand-over slot at this moment; the caller offers again in a later cycle.
    // [SW_DIAG_004] [SW_DIAG_010]
    [[nodiscard]]
    bool offer(const SDtcSnapshot& snapshot) noexcept override;

    // Snapshots written, and writes that failed.
    [[nodiscard]]
    std::uint64_t writes() const noexcept;

    [[nodiscard]]
    std::uint64_t failedWrites() const noexcept;

private:
    void run() noexcept;

    const CDtcFile& file_;
    std::thread thread_;
    std::mutex mutex_;
    std::condition_variable wakeUp_;
    SDtcSnapshot pending_;        // Guarded by mutex_.
    bool hasPending_ = false;     // Guarded by mutex_.
    bool stopRequested_ = false;  // Guarded by mutex_.
    std::atomic<std::uint64_t> writes_{0U};
    std::atomic<std::uint64_t> failedWrites_{0U};
};

}  // namespace cvc::diagnostics
