#include "simulation/simulated_obd_ecu.hpp"

#include <algorithm>
#include <chrono>

#include "diagnostics/iso_tp.hpp"
#include "vehicle/obd_pids.hpp"

namespace cvc::simulation {

namespace {

constexpr float kWarmCoolantDegC = 90.0F;
constexpr float kCoolantStepDegC = 0.05F;  // Per step: 2.5 degC per second at 50 Hz.
constexpr float kChargingVoltageV = 14.2F;
constexpr float kRestingVoltageV = 12.5F;
constexpr std::size_t kMaxFramesPerStep = 64U;
constexpr std::uint8_t kNegativeResponse = 0x7FU;
constexpr std::uint8_t kSubFunctionNotSupported = 0x12U;

}  // namespace

CSimulatedObdEcu::CSimulatedObdEcu(comm::ICanBus& bus, const vehicle::SGearRatios& ratios) noexcept
    : bus_(bus), ratios_(ratios) {}

void CSimulatedObdEcu::setEngineRunning(bool running) noexcept {
    engineRunning_ = running;
}

bool CSimulatedObdEcu::engineRunning() const noexcept {
    return engineRunning_;
}

void CSimulatedObdEcu::setSpeedKmh(float speedKmh) noexcept {
    speedKmh_ = std::max(0.0F, speedKmh);
}

float CSimulatedObdEcu::speedKmh() const noexcept {
    return speedKmh_;
}

void CSimulatedObdEcu::setGear(std::size_t gear) noexcept {
    if (gear >= 1U && gear <= ratios_.gears) {
        gear_ = gear;
    }
}

std::size_t CSimulatedObdEcu::gear() const noexcept {
    return gear_;
}

void CSimulatedObdEcu::setStoredDtc(std::size_t index, std::uint16_t dtc) noexcept {
    if (index < kMaxStoredDtcs) {
        storedDtcs_[index] = dtc;
    }
}

float CSimulatedObdEcu::engineSpeedRpm() const noexcept {
    if (!engineRunning_) {
        return 0.0F;
    }
    return std::max(kIdleRpm, speedKmh_ * ratios_.rpmPerKmh[gear_ - 1U]);
}

float CSimulatedObdEcu::coolantTempDegC() const noexcept {
    return coolantTempDegC_;
}

float CSimulatedObdEcu::moduleVoltageV() const noexcept {
    return engineRunning_ ? kChargingVoltageV : kRestingVoltageV;
}

std::uint64_t CSimulatedObdEcu::requestsAnswered() const noexcept {
    return requestsAnswered_;
}

bool CSimulatedObdEcu::init() noexcept {
    return true;
}

void CSimulatedObdEcu::step() noexcept {
    if (engineRunning_) {
        coolantTempDegC_ = std::min(kWarmCoolantDegC, coolantTempDegC_ + kCoolantStepDegC);
    }
    comm::SReceivedFrame received{};
    for (std::size_t read = 0U; read < kMaxFramesPerStep; ++read) {
        if (bus_.receive(received, std::chrono::milliseconds(0)) != comm::EReceiveResult::kReceived) {
            return;
        }
        if (received.frame.id == kFunctionalRequestId || received.frame.id == kPhysicalRequestId) {
            answer(received.frame);
        }
    }
}

void CSimulatedObdEcu::answer(const comm::SCanFrame& request) noexcept {
    if (diagnostics::iso_tp::frameType(request) != diagnostics::iso_tp::EFrameType::kSingle) {
        return;
    }
    const std::size_t length = request.data[0] & 0x0FU;
    const std::uint8_t service = request.data[1];
    std::array<std::uint8_t, diagnostics::iso_tp::kSingleFrameMaxData> response{};
    if (service == vehicle::kServiceCurrentData && length == 2U) {
        const std::uint8_t pid = request.data[2];
        const std::optional<vehicle::EObdValue> value = vehicle::valueOfPid(pid);
        if (!value.has_value()) {
            response = {kNegativeResponse, service, kSubFunctionNotSupported};
            send(response.data(), 3U);
            return;
        }
        float physical = 0.0F;
        switch (*value) {
            case vehicle::EObdValue::kVehicleSpeed:
                physical = speedKmh_;
                break;
            case vehicle::EObdValue::kEngineSpeed:
                physical = engineSpeedRpm();
                break;
            case vehicle::EObdValue::kCoolantTemp:
                physical = coolantTempDegC_;
                break;
            case vehicle::EObdValue::kModuleVoltage:
                physical = moduleVoltageV();
                break;
        }
        response[0] = static_cast<std::uint8_t>(service + vehicle::kPositiveResponseOffset);
        response[1] = pid;
        const std::size_t bytes = vehicle::encodePid(*value, physical, &response[2]);
        send(response.data(), 2U + bytes);
        return;
    }
    if (service == vehicle::kServiceStoredDtcs && length == 1U) {
        std::size_t count = 0U;
        response[0] = static_cast<std::uint8_t>(service + vehicle::kPositiveResponseOffset);
        for (const std::uint16_t dtc : storedDtcs_) {
            if (dtc != 0U) {
                response[2U + 2U * count] = static_cast<std::uint8_t>(dtc >> 8U);
                response[3U + 2U * count] = static_cast<std::uint8_t>(dtc & 0xFFU);
                ++count;
            }
        }
        response[1] = static_cast<std::uint8_t>(count);
        send(response.data(), 2U + 2U * count);
    }
}

void CSimulatedObdEcu::send(const std::uint8_t* data, std::size_t length) noexcept {
    comm::SCanFrame frame = diagnostics::iso_tp::paddedFrame(kResponseId);
    frame.data[0] = static_cast<std::uint8_t>(length);
    std::copy(data, data + length, frame.data.begin() + 1);
    if (bus_.send(frame) == comm::ESendResult::kAccepted) {
        ++requestsAnswered_;
    }
}

}  // namespace cvc::simulation
