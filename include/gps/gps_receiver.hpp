#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "core/clock.hpp"
#include "core/task.hpp"
#include "gps/gps_status.hpp"
#include "gps/nmea.hpp"
#include "gps/nmea_line_reader.hpp"
#include "platform/serial_port.hpp"
#include "shared_buffer/status_writer.hpp"

namespace cvc::gps {

// Reads the GPS receiver's NMEA output from a serial port in the cycle, without waiting, and publishes the
// latest valid RMC fix (SYS_LOC_001, SYS_TIME_001).
class CGpsReceiver final : public core::ITask {
public:
    static constexpr std::size_t kMaxBytesPerStep = 512U;  // 9600 baud is 960 bytes per second. [SW_GPS_004]
    // A receiver sends RMC once a second: two missed is no fix. [SW_GPS_003]
    static constexpr core::TDuration kFixMaxAge = std::chrono::seconds(2);

    // port: may be nullptr when the car has no GPS receiver; then there is never a fix (SYS_TIME_002).
    CGpsReceiver(core::IClock& clock, platform::ISerialPort* port,
                 shared_buffer::CStatusWriter<SGpsStatus> statusWriter) noexcept;

    CGpsReceiver(const CGpsReceiver&) = delete;
    CGpsReceiver& operator=(const CGpsReceiver&) = delete;
    CGpsReceiver(CGpsReceiver&&) = delete;
    CGpsReceiver& operator=(CGpsReceiver&&) = delete;
    ~CGpsReceiver() override = default;

    // Nothing to prepare; returns true (ADR 0020).
    [[nodiscard]]
    bool init() noexcept override;

    // [SW_GPS_001] [SW_GPS_002] [SW_GPS_003] [SW_GPS_004]
    void step() noexcept override;

    [[nodiscard]]
    std::uint64_t validFixes() const noexcept;
    // Sentences with a wrong checksum. [SW_GPS_001]
    [[nodiscard]]
    std::uint64_t badSentences() const noexcept;
    [[nodiscard]]
    bool portFailed() const noexcept;

private:
    void handleSentence(std::string_view sentence, core::TTimePoint now) noexcept;

    core::IClock& clock_;
    platform::ISerialPort* port_;
    shared_buffer::CStatusWriter<SGpsStatus> statusWriter_;
    CNmeaLineReader reader_;
    std::optional<SGpsFix> latest_{};
    core::TTimePoint latestAt_{};
    std::uint64_t validFixes_ = 0U;
    std::uint64_t badSentences_ = 0U;
    bool portFailed_ = false;
};

}  // namespace cvc::gps
