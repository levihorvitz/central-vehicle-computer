#include "drive_log/drive_log_writer.hpp"

#include <fcntl.h>
#include <unistd.h>
#include <chrono>
#include <cstdio>
#include <string_view>

namespace cvc::drive_log {

namespace {

constexpr auto kIdleSleep = std::chrono::milliseconds(50);
constexpr mode_t kFileMode = 0644;

}  // namespace

CDriveLogWriter::CDriveLogWriter(const char* directory) noexcept : directory_(directory) {}

CDriveLogWriter::~CDriveLogWriter() {
    stop();
}

bool CDriveLogWriter::start() {
    if (thread_.joinable()) {
        return false;
    }
    stopRequested_ = false;
    thread_ = std::thread([this] {
        run();
    });
    return true;
}

void CDriveLogWriter::stop() noexcept {
    if (thread_.joinable()) {
        stopRequested_ = true;
        thread_.join();
    }
    drain();
}

bool CDriveLogWriter::push(const SDriveRecord& record) noexcept {
    return queue_.tryPush(record);
}

std::uint64_t CDriveLogWriter::failedWrites() const noexcept {
    return failedWrites_;
}

void CDriveLogWriter::run() noexcept {
    while (!stopRequested_) {
        drain();
        std::this_thread::sleep_for(kIdleSleep);
    }
}

void CDriveLogWriter::drain() noexcept {
    while (queue_.tryPop(record_)) {
        write(record_);
    }
}

void CDriveLogWriter::write(const SDriveRecord& record) noexcept {
    switch (record.kind) {
        case SDriveRecord::EKind::kStart:
            openDrive(record.summary);
            return;
        case SDriveRecord::EKind::kSample: {
            if (csvFd_ < 0) {
                return;  // The file could not be created; counted when it failed.
            }
            const std::size_t length = formatSample(record.sample, line_);
            if (length == 0U || !writeAll(csvFd_, line_.data(), length)) {
                ++failedWrites_;
            }
            return;
        }
        case SDriveRecord::EKind::kEnd:
            closeDrive(record.summary);
            return;
    }
}

// A new file per drive; an existing file is never overwritten (O_EXCL).
void CDriveLogWriter::openDrive(const SDriveSummary& start) noexcept {
    if (csvFd_ >= 0) {
        ::close(csvFd_);  // A drive without an end record: keep what was written.
        csvFd_ = -1;
    }
    std::array<char, 512> csvPath{};
    if (formatDriveName(start.start.utcMs, driveName_) == 0U || !path(".csv", csvPath)) {
        ++failedWrites_;
        return;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): open() is variadic for the mode argument.
    csvFd_ = ::open(csvPath.data(), O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, kFileMode);
    if (csvFd_ < 0 || !writeAll(csvFd_, kCsvHeader.data(), kCsvHeader.size())) {
        ++failedWrites_;
    }
}

// The CSV file is synced to storage before the summary is written, so the summary never describes data
// that a power loss could still take away.
void CDriveLogWriter::closeDrive(const SDriveSummary& summary) noexcept {
    if (csvFd_ < 0) {
        return;
    }
    if (::fsync(csvFd_) != 0) {
        ++failedWrites_;
    }
    ::close(csvFd_);
    csvFd_ = -1;

    std::array<char, 512> summaryPath{};
    std::array<char, 512> text{};
    const std::size_t length = formatSummary(summary, text);
    if (length == 0U || !path(".summary.txt", summaryPath)) {
        ++failedWrites_;
        return;
    }
    // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): open() is variadic for the mode argument.
    const int fd = ::open(summaryPath.data(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, kFileMode);
    if (fd < 0) {
        ++failedWrites_;
        return;
    }
    if (!writeAll(fd, text.data(), length) || ::fsync(fd) != 0) {
        ++failedWrites_;
    }
    ::close(fd);
}

bool CDriveLogWriter::writeAll(int fd, const char* data, std::size_t length) noexcept {
    std::size_t done = 0U;
    while (done < length) {
        const ssize_t written = ::write(fd, data + done, length - done);
        if (written <= 0) {
            return false;
        }
        done += static_cast<std::size_t>(written);
    }
    return true;
}

bool CDriveLogWriter::path(const char* suffix, std::array<char, 512>& path) const noexcept {
    const int written = std::snprintf(path.data(), path.size(), "%s/%s%s", directory_, driveName_.data(), suffix);
    return written > 0 && static_cast<std::size_t>(written) < path.size();
}

}  // namespace cvc::drive_log
