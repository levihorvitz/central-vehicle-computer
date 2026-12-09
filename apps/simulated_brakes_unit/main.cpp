// The brake unit of the simulated car, as a separate process on the CAN bus.
// Keys: space presses or releases the brake pedal, + and - change the vehicle speed by 10 km/h, b makes the
// self-test fail or pass, s stops or resumes sending, q quits.

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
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
#include "simulation/simulated_brakes_unit.hpp"

namespace {

using cvc::apps::CRawTerminal;
using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::core::CCyclicScheduler;
using cvc::core::CSystemClock;
using cvc::core::ITask;
using cvc::simulation::CSimulatedBrakesUnit;

constexpr std::string_view kDefaultInterface = "vcan0";

CCyclicScheduler* gScheduler = nullptr;

extern "C" void onStopSignal(int /*signal*/) {
    if (gScheduler != nullptr) {
        gScheduler->requestStop();
    }
}

// Reads the keys pressed since the last cycle and applies them to the unit.
class CKeyboardTask final : public ITask {
public:
    CKeyboardTask(CSimulatedBrakesUnit& unit, CCyclicScheduler& scheduler) : unit_(unit), scheduler_(scheduler) {}

    [[nodiscard]]
    bool init() noexcept override {
        return true;
    }

    void step() override {
        char key = 0;
        bool changed = false;
        while (::read(STDIN_FILENO, &key, 1) == 1) {
            if (key == ' ') {
                unit_.setPedalPressed(!unit_.pedalPressed());
                changed = true;
            } else if (key == '+' || key == '-') {
                const float speedKmh = unit_.speedKmh() + (key == '+' ? kSpeedStepKmh : -kSpeedStepKmh);
                unit_.setSpeedKmh(std::clamp(speedKmh, 0.0F, kMaxSpeedKmh));
                changed = true;
            } else if (key == 'b') {
                unit_.setSelfTestFailing(!unit_.isSelfTestFailing());
                changed = true;
            } else if (key == 's') {
                unit_.setSending(!unit_.isSending());
                changed = true;
            } else if (key == 'q') {
                scheduler_.requestStop();
            }
        }
        if (changed) {
            printState();
        }
    }

    void printState() const {
        std::printf("\rBrake pedal: %-8s  Speed: %3.0f km/h  BIT: %-4s  Sending BRAKE_STATUS: %-3s ",
                    unit_.pedalPressed() ? "PRESSED" : "released", static_cast<double>(unit_.speedKmh()),
                    unit_.isSelfTestFailing() ? "FAIL" : "ok", unit_.isSending() ? "yes" : "NO");
        std::fflush(stdout);
    }

private:
    static constexpr float kSpeedStepKmh = 10.0F;
    static constexpr float kMaxSpeedKmh = 200.0F;

    CSimulatedBrakesUnit& unit_;
    CCyclicScheduler& scheduler_;
};

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("simulated_brakes_unit", argc, argv)) {
        return EXIT_SUCCESS;
    }

    const std::string_view interfaceName = argc > 1 ? std::string_view(argv[1]) : kDefaultInterface;

    CSystemClock clock;
    CSocketCanBus bus(clock);
    CSimulatedBrakesUnit unit(bus);
    CCyclicScheduler scheduler(clock, cvc::app::kCyclePeriod);
    CKeyboardTask keyboard(unit, scheduler);

    // Keys are read only from a terminal in raw mode: a plain read() on other input could block the cycle.
    const CRawTerminal terminal;
    if (!terminal.isActive()) {
        std::fprintf(stderr, "warning: stdin is not a terminal; keys are not read\n");
    }
    if ((terminal.isActive() && (!keyboard.init() || !scheduler.registerTask(keyboard))) || !unit.init() ||
        !scheduler.registerTask(unit)) {
        std::fprintf(stderr, "failed to initialise or register the tasks\n");
        return EXIT_FAILURE;
    }
    if (bus.open(interfaceName, EBusMode::kSimulation) != EOpenResult::kOpened) {
        std::fprintf(stderr, "cannot open CAN interface %.*s\n", static_cast<int>(interfaceName.size()),
                     interfaceName.data());
        return EXIT_FAILURE;
    }
    gScheduler = &scheduler;
    std::signal(SIGINT, onStopSignal);
    std::signal(SIGTERM, onStopSignal);
    std::printf(
        "Simulated brake unit on %.*s. Space: press/release the pedal, +/-: speed, b: fail/pass self-test, "
        "s: stop/resume sending, q: quit.\n",
        static_cast<int>(interfaceName.size()), interfaceName.data());
    keyboard.printState();

    scheduler.run();
    gScheduler = nullptr;
    bus.close();
    std::printf("\nStopped. Failed sends: %llu\n", static_cast<unsigned long long>(unit.failedSends()));
    return EXIT_SUCCESS;
}
