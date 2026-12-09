#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "core/clock.hpp"
#include "core/task.hpp"
#include "shared_buffer/status_writer.hpp"
#include "vehicle/obd_pids.hpp"
#include "vehicle/request_rate_limiter.hpp"
#include "vehicle/vehicle_values.hpp"

namespace cvc::vehicle {

// Reads vehicle speed, engine speed, coolant temperature and control-module voltage from the real vehicle
// with OBD-II service 01 (SYS_VEH_001), one request at a time, in turn, within the rate limit (SYS_SAFE_002).
// Requests go to the functional address 0x7DF; the first answer from an engine control unit (0x7E8 to 0x7EF)
// counts. It never waits in the cycle: a request is sent in one cycle and its answer taken in a later one.
class CObdPoller final : public core::ITask {
public:
    static constexpr comm::TMessageId kRequestId = 0x7DFU;        // [SW_OBD_001]
    static constexpr comm::TMessageId kFirstResponseId = 0x7E8U;  // [SW_OBD_001]
    static constexpr std::size_t kResponseIds = 8U;               // 0x7E8 to 0x7EF.
    // P2CAN is at most 50 ms (ISO 15765-4); twice that before giving up on an answer. [SW_OBD_003]
    static constexpr core::TDuration kResponseTimeout = std::chrono::milliseconds(100);
    // A value not read again for this long is unknown: five rounds of the four values at 20 per second.
    static constexpr core::TDuration kValueMaxAge = std::chrono::seconds(1);  // [SW_OBD_005]

    CObdPoller(core::IClock& clock, comm::CCanRxDispatcher& dispatcher, comm::ICanBus& bus,
               shared_buffer::CStatusWriter<SVehicleValues> valuesWriter) noexcept;

    CObdPoller(const CObdPoller&) = delete;
    CObdPoller& operator=(const CObdPoller&) = delete;
    CObdPoller(CObdPoller&&) = delete;
    CObdPoller& operator=(CObdPoller&&) = delete;
    ~CObdPoller() override = default;

    // Registers the response identifiers with the dispatcher (the first time) and resets the poller (ADR 0020).
    [[nodiscard]]
    bool init() noexcept override;

    // [SW_OBD_001] [SW_OBD_002] [SW_OBD_003] [SW_OBD_004] [SW_OBD_005] [SW_OBD_006]
    void step() noexcept override;

    [[nodiscard]]
    std::uint64_t requestsSent() const noexcept;
    // Requests without an answer within kResponseTimeout. [SW_OBD_003]
    [[nodiscard]]
    std::uint64_t timeouts() const noexcept;
    // Answers 7F 01 <code>: the vehicle does not support a PID. [SW_OBD_004]
    [[nodiscard]]
    std::uint64_t negativeResponses() const noexcept;
    [[nodiscard]]
    std::uint64_t failedSends() const noexcept;

private:
    void handleResponse(const comm::SCanFrame& frame, core::TTimePoint now) noexcept;
    void sendNextRequest(core::TTimePoint now) noexcept;
    void publish(core::TTimePoint now) noexcept;

    core::IClock& clock_;
    comm::CCanRxDispatcher& dispatcher_;
    comm::ICanBus& bus_;
    shared_buffer::CStatusWriter<SVehicleValues> valuesWriter_;
    CRequestRateLimiter limiter_;
    std::array<std::optional<float>, kObdValueCount> latest_{};
    std::array<core::TTimePoint, kObdValueCount> readAt_{};
    std::size_t next_ = 0U;  // The value to request next.
    std::optional<EObdValue> outstanding_{};
    core::TTimePoint sentAt_{};
    bool registered_ = false;
    std::uint64_t requestsSent_ = 0U;
    std::uint64_t timeouts_ = 0U;
    std::uint64_t negativeResponses_ = 0U;
    std::uint64_t failedSends_ = 0U;
};

}  // namespace cvc::vehicle
