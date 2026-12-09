// The battery, door and air conditioning units of the simulated car, three units run by one process so the
// demo needs fewer terminals. Each has its own CAN socket, so each receives every frame, as a separate unit
// would.
// Keys: v cycles the battery voltage (normal, low, high), 1 to 4 open or close a door, a switches the A/C on
// or off, c forces the compressor on (it then ignores the command), b makes the three self-tests fail or pass,
// q quits.

#include <array>
#include <csignal>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <initializer_list>
#include <string_view>

#include <unistd.h>

#include "app/system_config.hpp"
#include "comm/can_bus.hpp"
#include "comm/socket_can_bus.hpp"
#include "common/raw_terminal.hpp"
#include "common/version_option.hpp"
#include "core/scheduler.hpp"
#include "core/system_clock.hpp"
#include "core/task.hpp"
#include "simulation/simulated_air_conditioning_unit.hpp"
#include "simulation/simulated_battery_unit.hpp"
#include "simulation/simulated_doors_unit.hpp"

namespace {

using cvc::apps::CRawTerminal;
using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::core::CCyclicScheduler;
using cvc::core::CSystemClock;
using cvc::core::ITask;
using cvc::simulation::CSimulatedAirConditioningUnit;
using cvc::simulation::CSimulatedBatteryUnit;
using cvc::simulation::CSimulatedDoorsUnit;

constexpr std::string_view kDefaultInterface = "vcan0";
// Normal, low (below 11.8 V: a Warning) and high (above 15.0 V: Degraded, so Limited).
constexpr std::array<float, 3> kVoltagesV{CSimulatedBatteryUnit::kNormalVoltageV, 11.2F, 15.8F};

CCyclicScheduler* gScheduler = nullptr;

extern "C" void onStopSignal(int /*signal*/) {
    if (gScheduler != nullptr) {
        gScheduler->requestStop();
    }
}

// Reads the keys pressed since the last cycle and applies them to the units; shows their state every second.
class CKeyboardTask final : public ITask {
public:
    CKeyboardTask(CSimulatedBatteryUnit& battery, CSimulatedDoorsUnit& doors,
                  CSimulatedAirConditioningUnit& airConditioning, CCyclicScheduler& scheduler)
        : battery_(battery), doors_(doors), airConditioning_(airConditioning), scheduler_(scheduler) {}

    [[nodiscard]]
    bool init() noexcept override {
        return true;
    }

    void step() override {
        char key = 0;
        while (::read(STDIN_FILENO, &key, 1) == 1) {
            apply(key);
        }
        if (++steps_ >= kStepsPerPrint) {
            printState();
            steps_ = 0U;
        }
    }

    void printState() const {
        std::printf(
            "\rBattery %4.1f V  Doors %c%c%c%c  A/C %-3s allowed %-3s compressor %-3s%s cabin %4.1f degC  BIT %-4s ",
            static_cast<double>(battery_.voltageV()), doorChar(0U), doorChar(1U), doorChar(2U), doorChar(3U),
            airConditioning_.isSwitchedOn() ? "on" : "off", airConditioning_.compressorAllowed() ? "yes" : "no",
            airConditioning_.compressorOn() ? "ON" : "off", airConditioning_.isCompressorForced() ? "!" : " ",
            static_cast<double>(airConditioning_.cabinTempDegC()), battery_.isSelfTestFailing() ? "FAIL" : "ok");
        std::fflush(stdout);
    }

private:
    static constexpr std::size_t kStepsPerPrint = 50U;  // Once a second at 50 Hz.

    void apply(char key) {
        if (key == 'v') {
            voltageIndex_ = (voltageIndex_ + 1U) % kVoltagesV.size();
            battery_.setVoltageV(kVoltagesV[voltageIndex_]);
        } else if (key >= '1' && key <= '4') {
            const auto door = static_cast<std::size_t>(key - '1');
            doors_.setDoorOpen(door, !doors_.isDoorOpen(door));
        } else if (key == 'a') {
            airConditioning_.setSwitchedOn(!airConditioning_.isSwitchedOn());
        } else if (key == 'c') {
            airConditioning_.setCompressorForced(!airConditioning_.isCompressorForced());
        } else if (key == 'b') {
            const bool failing = !battery_.isSelfTestFailing();
            battery_.setSelfTestFailing(failing);
            doors_.setSelfTestFailing(failing);
            airConditioning_.setSelfTestFailing(failing);
        } else if (key == 'q') {
            scheduler_.requestStop();
            return;
        } else {
            return;
        }
        printState();
    }

    [[nodiscard]]
    char doorChar(std::size_t door) const {
        return doors_.isDoorOpen(door) ? static_cast<char>('1' + door) : '-';
    }

    CSimulatedBatteryUnit& battery_;
    CSimulatedDoorsUnit& doors_;
    CSimulatedAirConditioningUnit& airConditioning_;
    CCyclicScheduler& scheduler_;
    std::size_t voltageIndex_ = 0U;
    std::size_t steps_ = 0U;
};

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("simulated_body_units", argc, argv)) {
        return EXIT_SUCCESS;
    }

    const std::string_view interfaceName = argc > 1 ? std::string_view(argv[1]) : kDefaultInterface;

    CSystemClock clock;
    CSocketCanBus batteryBus(clock);
    CSocketCanBus doorsBus(clock);
    CSocketCanBus airConditioningBus(clock);
    CSimulatedBatteryUnit battery(batteryBus);
    CSimulatedDoorsUnit doors(doorsBus);
    CSimulatedAirConditioningUnit airConditioning(airConditioningBus);
    CCyclicScheduler scheduler(clock, cvc::app::kCyclePeriod);
    CKeyboardTask keyboard(battery, doors, airConditioning, scheduler);

    // Keys are read only from a terminal in raw mode: a plain read() on other input could block the cycle.
    const CRawTerminal terminal;
    if (!terminal.isActive()) {
        std::fprintf(stderr, "warning: stdin is not a terminal; keys are not read\n");
    }
    if ((terminal.isActive() && (!keyboard.init() || !scheduler.registerTask(keyboard))) || !battery.init() ||
        !doors.init() || !airConditioning.init() || !scheduler.registerTask(battery) ||
        !scheduler.registerTask(doors) || !scheduler.registerTask(airConditioning)) {
        std::fprintf(stderr, "failed to initialise or register the tasks\n");
        return EXIT_FAILURE;
    }
    for (CSocketCanBus* bus : {&batteryBus, &doorsBus, &airConditioningBus}) {
        if (bus->open(interfaceName, EBusMode::kSimulation) != EOpenResult::kOpened) {
            std::fprintf(stderr, "cannot open CAN interface %.*s\n", static_cast<int>(interfaceName.size()),
                         interfaceName.data());
            return EXIT_FAILURE;
        }
    }
    gScheduler = &scheduler;
    std::signal(SIGINT, onStopSignal);
    std::signal(SIGTERM, onStopSignal);
    std::printf(
        "Simulated battery, door and A/C units on %.*s. v: battery voltage, 1-4: doors, a: A/C switch, "
        "c: force compressor, b: fail/pass self-tests, q: quit.\n",
        static_cast<int>(interfaceName.size()), interfaceName.data());
    keyboard.printState();

    scheduler.run();
    gScheduler = nullptr;
    batteryBus.close();
    doorsBus.close();
    airConditioningBus.close();
    std::printf("\nStopped. Failed sends: battery %llu, doors %llu, A/C %llu\n",
                static_cast<unsigned long long>(battery.failedSends()),
                static_cast<unsigned long long>(doors.failedSends()),
                static_cast<unsigned long long>(airConditioning.failedSends()));
    return EXIT_SUCCESS;
}
