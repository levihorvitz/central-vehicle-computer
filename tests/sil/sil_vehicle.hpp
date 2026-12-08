#pragma once

#include <array>
#include <cstddef>
#include <functional>
#include <optional>

#include "app/central_vehicle_computer.hpp"
#include "comm/message_codec.hpp"
#include "core/liveness.hpp"
#include "fakes/fake_can_bus.hpp"
#include "fakes/fake_clock.hpp"
#include "sil/sil_can_bus.hpp"
#include "simulation/simulated_air_conditioning_unit.hpp"
#include "simulation/simulated_battery_unit.hpp"
#include "simulation/simulated_brakes_unit.hpp"
#include "simulation/simulated_doors_unit.hpp"
#include "simulation/simulated_engine_unit.hpp"
#include "simulation/simulated_lighting_unit.hpp"

namespace cvc::sil {

// The simulated vehicle around the central computer in the software-in-the-loop test: the six simulated
// units, each on its own bus as on a real CAN bus. It runs on the computer's logic thread, after every
// cycle (it is the scheduler's liveness listener), so the whole test runs in the fake clock's time:
//  1. carries the frames the computer sent to every unit, and records VEHICLE_STATE and DASHBOARD_STATUS;
//  2. calls the scenario of the test, which may change a unit (press the pedal, stop a unit sending);
//  3. steps every unit, carries the frames they sent to the computer, and waits until the computer's
//     receive thread has queued them for the next cycle;
//  4. asks the computer to stop after the number of cycles the test asked for.
class CSilVehicle final : public core::ILivenessListener {
public:
    using TScenario = std::function<void(std::size_t cycle)>;

    CSilVehicle(test::CFakeClock& clock, CSilCanBus& computerBus);

    CSilVehicle(const CSilVehicle&) = delete;
    CSilVehicle& operator=(const CSilVehicle&) = delete;
    CSilVehicle(CSilVehicle&&) = delete;
    CSilVehicle& operator=(CSilVehicle&&) = delete;
    ~CSilVehicle() override = default;

    // Opens the unit buses; returns false if one fails.
    [[nodiscard]]
    bool open();

    // Runs the computer (its real run(): start-up, cycles, shutdown) for the given number of cycles, with
    // this vehicle around it; the scenario is called in every cycle. Returns what the computer's run() does.
    [[nodiscard]]
    bool run(app::CCentralVehicleComputer& computer, std::size_t cycles, TScenario scenario);

    void onAlive() override;

    [[nodiscard]]
    simulation::CSimulatedEngineUnit& engine() noexcept {
        return engine_;
    }
    [[nodiscard]]
    simulation::CSimulatedBrakesUnit& brakes() noexcept {
        return brakes_;
    }
    [[nodiscard]]
    simulation::CSimulatedLightingUnit& lighting() noexcept {
        return lighting_;
    }
    [[nodiscard]]
    simulation::CSimulatedBatteryUnit& battery() noexcept {
        return battery_;
    }

    // What the computer sent last (E2E bytes not checked), and when things last changed. A time is the time of
    // the cycle in which the computer sent the frame, or in which the unit acted on it.
    [[nodiscard]]
    std::optional<comm::EVehicleState> vehicleState() const noexcept {
        return vehicleState_;
    }
    [[nodiscard]]
    const std::optional<comm::SDashboardStatus>& dashboard() const noexcept {
        return dashboard_;
    }
    // When the computer last switched to this state.
    [[nodiscard]]
    std::optional<core::TTimePoint> enteredAt(comm::EVehicleState state) const noexcept;
    // When the lighting unit last turned its brake lights on or off.
    [[nodiscard]]
    std::optional<core::TTimePoint> brakeLightsOnAt() const noexcept {
        return brakeLightsOnAt_;
    }
    [[nodiscard]]
    std::optional<core::TTimePoint> brakeLightsOffAt() const noexcept {
        return brakeLightsOffAt_;
    }
    // When the computer last turned the amber or the red dashboard lamp on.
    [[nodiscard]]
    std::optional<core::TTimePoint> amberLampOnAt() const noexcept {
        return amberLampOnAt_;
    }
    [[nodiscard]]
    std::optional<core::TTimePoint> redLampOnAt() const noexcept {
        return redLampOnAt_;
    }

    // False if the computer's receive thread once did not take the frames within five seconds.
    [[nodiscard]]
    bool framesAlwaysReceived() const noexcept {
        return framesAlwaysReceived_;
    }

private:
    void carryToUnits();
    void record(const comm::SVehicleState& message);
    void record(const comm::SDashboardStatus& message);
    void recordBrakeLights();
    void carryToComputer();

    test::CFakeClock& clock_;
    CSilCanBus& computerBus_;

    test::CFakeCanBus engineBus_{clock_};
    test::CFakeCanBus brakesBus_{clock_};
    test::CFakeCanBus lightingBus_{clock_};
    test::CFakeCanBus batteryBus_{clock_};
    test::CFakeCanBus doorsBus_{clock_};
    test::CFakeCanBus airConditioningBus_{clock_};
    std::array<test::CFakeCanBus*, 6U> unitBuses_{&engineBus_,  &brakesBus_, &lightingBus_,
                                                  &batteryBus_, &doorsBus_,  &airConditioningBus_};

    simulation::CSimulatedEngineUnit engine_{engineBus_};
    simulation::CSimulatedBrakesUnit brakes_{brakesBus_};
    simulation::CSimulatedLightingUnit lighting_{lightingBus_};
    simulation::CSimulatedBatteryUnit battery_{batteryBus_};
    simulation::CSimulatedDoorsUnit doors_{doorsBus_};
    simulation::CSimulatedAirConditioningUnit airConditioning_{airConditioningBus_};

    app::CCentralVehicleComputer* computer_ = nullptr;
    std::size_t stopAfterCycles_ = 0U;
    TScenario scenario_;
    std::size_t cycles_ = 0U;
    std::optional<comm::EVehicleState> vehicleState_;
    std::array<std::optional<core::TTimePoint>, 4U> stateEnteredAt_{};  // Indexed by EVehicleState.
    std::optional<comm::SDashboardStatus> dashboard_;
    std::optional<core::TTimePoint> amberLampOnAt_;
    std::optional<core::TTimePoint> redLampOnAt_;
    bool brakeLightsOn_ = false;
    std::optional<core::TTimePoint> brakeLightsOnAt_;
    std::optional<core::TTimePoint> brakeLightsOffAt_;
    bool framesAlwaysReceived_ = true;
};

}  // namespace cvc::sil
