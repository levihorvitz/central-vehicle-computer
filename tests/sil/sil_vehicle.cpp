#include "sil/sil_vehicle.hpp"

#include <utility>

namespace cvc::sil {

using comm::SCanFrame;

CSilVehicle::CSilVehicle(test::CFakeClock& clock, CSilCanBus& computerBus) : clock_(clock), computerBus_(computerBus) {}

bool CSilVehicle::open() {
    for (test::CFakeCanBus* const bus : unitBuses_) {
        if (bus->open(test::CFakeCanBus::kInterfaceName, comm::EBusMode::kSimulation) != comm::EOpenResult::kOpened) {
            return false;
        }
    }
    return true;
}

bool CSilVehicle::run(app::CCentralVehicleComputer& computer, std::size_t cycles, TScenario scenario) {
    computer_ = &computer;
    stopAfterCycles_ = cycles;
    scenario_ = std::move(scenario);
    return computer.run();
}

void CSilVehicle::onAlive() {
    ++cycles_;
    carryToUnits();
    if (scenario_) {
        scenario_(cycles_);
    }
    engine_.step();
    brakes_.step();
    lighting_.step();
    battery_.step();
    doors_.step();
    airConditioning_.step();
    recordBrakeLights();
    carryToComputer();
    if (!computerBus_.waitUntilReceived()) {
        framesAlwaysReceived_ = false;
    }
    if (cycles_ >= stopAfterCycles_ && computer_ != nullptr) {
        computer_->requestStop();
    }
}

void CSilVehicle::carryToUnits() {
    SCanFrame frame;
    while (computerBus_.takeTransmitted(frame)) {
        if (frame.id == comm::SVehicleState::kId) {
            comm::SVehicleState message;
            comm::decode(frame.data, message);
            record(message);
        } else if (frame.id == comm::SDashboardStatus::kId) {
            comm::SDashboardStatus message;
            comm::decode(frame.data, message);
            record(message);
        }
        for (test::CFakeCanBus* const bus : unitBuses_) {
            bus->deliver(frame);
        }
    }
}

std::optional<core::TTimePoint> CSilVehicle::enteredAt(comm::EVehicleState state) const noexcept {
    return stateEnteredAt_.at(static_cast<std::size_t>(state));
}

void CSilVehicle::record(const comm::SVehicleState& message) {
    if (vehicleState_ != message.vehicleState) {
        stateEnteredAt_.at(static_cast<std::size_t>(message.vehicleState)) = clock_.now();
    }
    vehicleState_ = message.vehicleState;
}

void CSilVehicle::record(const comm::SDashboardStatus& message) {
    if (message.amberLamp && (!dashboard_.has_value() || !dashboard_->amberLamp)) {
        amberLampOnAt_ = clock_.now();
    }
    if (message.redLamp && (!dashboard_.has_value() || !dashboard_->redLamp)) {
        redLampOnAt_ = clock_.now();
    }
    dashboard_ = message;
}

void CSilVehicle::recordBrakeLights() {
    const bool on = lighting_.brakeLightsOn();
    if (on && !brakeLightsOn_) {
        brakeLightsOnAt_ = clock_.now();
    } else if (!on && brakeLightsOn_) {
        brakeLightsOffAt_ = clock_.now();
    }
    brakeLightsOn_ = on;
}

void CSilVehicle::carryToComputer() {
    SCanFrame frame;
    for (test::CFakeCanBus* const bus : unitBuses_) {
        while (bus->takeTransmitted(frame)) {
            computerBus_.deliver(frame);
        }
    }
}

}  // namespace cvc::sil
