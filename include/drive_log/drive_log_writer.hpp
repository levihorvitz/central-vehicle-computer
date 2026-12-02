#pragma once

#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <thread>

#include "core/spsc_ring_buffer.hpp"
#include "drive_log/drive_log_format.hpp"
#include "drive_log/drive_record.hpp"
#include "drive_log/drive_record_sink.hpp"

namespace cvc::drive_log {

// Writes the drive records to files in a thread of its own, so that file writes never wait in the cycle
// (ADR 0001). Each drive is a CSV file, <name>.csv, with a line per sample, and a summary file,
// <name>.summary.txt, written at its end. The logic thread hands records over through a lock-free queue.
class CDriveLogWriter final : public IDriveRecordSink {
public:
    static constexpr std::size_t kQueueCapacity = 256U;  // 51 s of samples at 5 per second. [SW_LOG_003]

    // directory: an existing directory, valid for the lifetime of the writer.
    explicit CDriveLogWriter(const char* directory) noexcept;

    CDriveLogWriter(const CDriveLogWriter&) = delete;
    CDriveLogWriter& operator=(const CDriveLogWriter&) = delete;
    CDriveLogWriter(CDriveLogWriter&&) = delete;
    CDriveLogWriter& operator=(CDriveLogWriter&&) = delete;
    ~CDriveLogWriter() override;

    [[nodiscard]]
    bool start();

    // Writes every record still queued, then stops the thread.
    void stop() noexcept;

    // [SW_LOG_003]
    [[nodiscard]]
    bool push(const SDriveRecord& record) noexcept override;

    // Writes that failed: a file that could not be created or a write that did not complete. [SW_LOG_003]
    [[nodiscard]]
    std::uint64_t failedWrites() const noexcept;

    // Writes the records queued now; the thread calls it, and tests may call it while the thread is not
    // running.
    void drain() noexcept;

private:
    void run() noexcept;
    void write(const SDriveRecord& record) noexcept;
    void openDrive(const SDriveSummary& start) noexcept;
    void closeDrive(const SDriveSummary& summary) noexcept;
    [[nodiscard]]
    static bool writeAll(int fd, const char* data, std::size_t length) noexcept;
    [[nodiscard]]
    bool path(const char* suffix, std::array<char, 512>& path) const noexcept;

    const char* directory_;
    core::CSpscRingBuffer<SDriveRecord, kQueueCapacity> queue_;
    std::thread thread_;
    std::atomic<bool> stopRequested_{false};
    std::atomic<std::uint64_t> failedWrites_{0U};
    int csvFd_ = -1;  // The CSV file of the drive in progress; only the writer thread uses it.
    TFileName driveName_{};
    TLine line_{};
    SDriveRecord record_{};
};

}  // namespace cvc::drive_log
