#pragma once

#include <chrono>
#include <cstdint>

#include "core/clock.hpp"
#include "core/task.hpp"
#include "diagnostics/wall_clock.hpp"
#include "drive_log/drive_record.hpp"
#include "drive_log/drive_record_sink.hpp"
#include "drive_log/speed_comparison.hpp"
#include "gps/gps_status.hpp"
#include "shared_buffer/status_entry.hpp"
#include "vehicle/gear_estimator.hpp"
#include "vehicle/vehicle_values.hpp"

namespace cvc::drive_log {

// Finds the drives and logs them (SYS_VEH_004): a drive starts when the engine runs, and ends when the
// engine has not run for kDriveEndTime, or when the logger stops. During a drive it samples the vehicle
// values, the position and the gear every kSamplePeriod, and at the end it adds the speed comparison.
class CDriveLogger final : public core::ITask {
public:
    static constexpr core::TDuration kSamplePeriod = std::chrono::milliseconds(200);  // [SW_LOG_002]
    // A stop at a level crossing or a stall is not the end of the drive. [SW_LOG_001]
    static constexpr core::TDuration kDriveEndTime = std::chrono::seconds(30);

    CDriveLogger(core::IClock& clock, const diagnostics::IWallClock& systemClock,
                 const shared_buffer::CStatusEntry<vehicle::SVehicleValues>& valuesReader,
                 const shared_buffer::CStatusEntry<gps::SGpsStatus>& gpsReader,
                 const vehicle::CGearEstimator& gearEstimator, IDriveRecordSink& sink) noexcept;

    CDriveLogger(const CDriveLogger&) = delete;
    CDriveLogger& operator=(const CDriveLogger&) = delete;
    CDriveLogger(CDriveLogger&&) = delete;
    CDriveLogger& operator=(CDriveLogger&&) = delete;
    ~CDriveLogger() override = default;

    // Nothing to prepare; returns true (ADR 0020).
    [[nodiscard]]
    bool init() noexcept override;

    // [SW_LOG_001] [SW_LOG_002] [SW_LOG_004]
    void step() noexcept override;

    // Ends the drive in progress, if any; call when the logger stops. [SW_LOG_001]
    void finish() noexcept;

    [[nodiscard]]
    bool inDrive() const noexcept;
    [[nodiscard]]
    std::uint32_t drives() const noexcept;
    // Records the writer could not take. [SW_LOG_003]
    [[nodiscard]]
    std::uint64_t lostRecords() const noexcept;

private:
    [[nodiscard]]
    gps::STimestamp timestamp(core::TTimePoint now) const noexcept;
    void startDrive(core::TTimePoint now) noexcept;
    void sample(core::TTimePoint now) noexcept;
    void endDrive(core::TTimePoint now) noexcept;
    void push(const SDriveRecord& record) noexcept;

    core::IClock& clock_;
    const diagnostics::IWallClock& systemClock_;
    const shared_buffer::CStatusEntry<vehicle::SVehicleValues>& valuesReader_;
    const shared_buffer::CStatusEntry<gps::SGpsStatus>& gpsReader_;
    const vehicle::CGearEstimator& gearEstimator_;
    IDriveRecordSink& sink_;
    bool inDrive_ = false;
    core::TTimePoint nextSample_{};
    core::TTimePoint engineLastRunning_{};
    SDriveSummary summary_{};
    CSpeedComparison speedComparison_;
    SDriveRecord record_{};  // Built here rather than on the stack of each call.
    std::uint32_t drives_ = 0U;
    std::uint64_t lostRecords_ = 0U;
};

}  // namespace cvc::drive_log
