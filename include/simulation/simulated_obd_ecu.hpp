#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "comm/can_bus.hpp"
#include "comm/can_frame.hpp"
#include "core/task.hpp"
#include "vehicle/gear_estimator.hpp"

namespace cvc::simulation {

// The engine control unit of a real car as an OBD-II tester sees it, for the car stage on vcan0: it answers
// service 01 for PIDs 05, 0C, 0D and 42, service 03 with its stored DTCs, and 7F 01 12 for any other PID, on
// 0x7E8, to requests on 0x7DF (functional) and 0x7E0 (physical). It drives: the engine speed follows the
// speed and the gear, the coolant warms up while the engine runs.
class CSimulatedObdEcu final : public core::ITask {
public:
    static constexpr comm::TMessageId kFunctionalRequestId = 0x7DFU;
    static constexpr comm::TMessageId kPhysicalRequestId = 0x7E0U;
    static constexpr comm::TMessageId kResponseId = 0x7E8U;
    static constexpr float kIdleRpm = 800.0F;
    static constexpr std::size_t kMaxStoredDtcs = 2U;  // Answered in a single frame.

    CSimulatedObdEcu(comm::ICanBus& bus, const vehicle::SGearRatios& ratios) noexcept;

    CSimulatedObdEcu(const CSimulatedObdEcu&) = delete;
    CSimulatedObdEcu& operator=(const CSimulatedObdEcu&) = delete;
    CSimulatedObdEcu(CSimulatedObdEcu&&) = delete;
    CSimulatedObdEcu& operator=(CSimulatedObdEcu&&) = delete;
    ~CSimulatedObdEcu() override = default;

    void setEngineRunning(bool running) noexcept;
    [[nodiscard]]
    bool engineRunning() const noexcept;
    void setSpeedKmh(float speedKmh) noexcept;
    [[nodiscard]]
    float speedKmh() const noexcept;
    // 1 to the number of gears of the ratios.
    void setGear(std::size_t gear) noexcept;
    [[nodiscard]]
    std::size_t gear() const noexcept;
    void setStoredDtc(std::size_t index, std::uint16_t dtc) noexcept;

    [[nodiscard]]
    float engineSpeedRpm() const noexcept;
    [[nodiscard]]
    float coolantTempDegC() const noexcept;
    [[nodiscard]]
    float moduleVoltageV() const noexcept;
    [[nodiscard]]
    std::uint64_t requestsAnswered() const noexcept;

    // Nothing to prepare; returns true (ADR 0020).
    [[nodiscard]]
    bool init() noexcept override;

    // Warms the coolant, then answers every request waiting on the bus.
    void step() noexcept override;

private:
    void answer(const comm::SCanFrame& request) noexcept;
    void send(const std::uint8_t* data, std::size_t length) noexcept;

    comm::ICanBus& bus_;
    vehicle::SGearRatios ratios_;
    bool engineRunning_ = true;
    float speedKmh_ = 0.0F;
    std::size_t gear_ = 1U;
    float coolantTempDegC_ = 20.0F;
    std::array<std::uint16_t, kMaxStoredDtcs> storedDtcs_{};
    std::uint64_t requestsAnswered_ = 0U;
};

}  // namespace cvc::simulation
