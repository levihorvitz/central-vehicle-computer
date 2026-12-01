// The brake unit of the simulated car, as a separate process on the CAN bus.
// Keys: space presses or releases the brake pedal, s stops or resumes sending, q quits.

#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include <termios.h>
#include <unistd.h>

#include "app/system_config.hpp"
#include "comm/can_bus.hpp"
#include "comm/socket_can_bus.hpp"
#include "core/scheduler.hpp"
#include "core/system_clock.hpp"
#include "core/task.hpp"
#include "simulation/simulated_brakes_unit.hpp"

namespace {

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

// Puts the terminal in non-canonical mode without echo, so single key presses can be read
// without waiting; restores the previous mode on destruction.
class CRawTerminal final {
public:
    CRawTerminal() noexcept {
        if (::isatty(STDIN_FILENO) == 0 || ::tcgetattr(STDIN_FILENO, &saved_) != 0) {
            return;
        }
        termios raw = saved_;
        raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
        raw.c_cc[VMIN] = 0;
        raw.c_cc[VTIME] = 0;
        active_ = ::tcsetattr(STDIN_FILENO, TCSANOW, &raw) == 0;
    }

    CRawTerminal(const CRawTerminal&) = delete;
    CRawTerminal& operator=(const CRawTerminal&) = delete;
    CRawTerminal(CRawTerminal&&) = delete;
    CRawTerminal& operator=(CRawTerminal&&) = delete;

    ~CRawTerminal() {
        if (active_) {
            ::tcsetattr(STDIN_FILENO, TCSANOW, &saved_);
        }
    }

    [[nodiscard]]
    bool isActive() const noexcept {
        return active_;
    }

private:
    termios saved_{};
    bool active_ = false;
};

// Reads the keys pressed since the last cycle and applies them to the unit.
class CKeyboardTask final : public ITask {
public:
    CKeyboardTask(CSimulatedBrakesUnit& unit, CCyclicScheduler& scheduler) : unit_(unit), scheduler_(scheduler) {}

    void step() override {
        char key = 0;
        bool changed = false;
        while (::read(STDIN_FILENO, &key, 1) == 1) {
            if (key == ' ') {
                unit_.setPedalPressed(!unit_.pedalPressed());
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
        std::printf("\rBrake pedal: %-8s  Sending BRAKE_STATUS: %-3s ", unit_.pedalPressed() ? "PRESSED" : "released",
                    unit_.isSending() ? "yes" : "NO");
        std::fflush(stdout);
    }

private:
    CSimulatedBrakesUnit& unit_;
    CCyclicScheduler& scheduler_;
};

}  // namespace

int main(int argc, char** argv) {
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
    if ((terminal.isActive() && !scheduler.registerTask(keyboard)) || !scheduler.registerTask(unit)) {
        std::fprintf(stderr, "failed to register the tasks\n");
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
    std::printf("Simulated brake unit on %.*s. Space: press/release the pedal, s: stop/resume sending, q: quit.\n",
                static_cast<int>(interfaceName.size()), interfaceName.data());
    keyboard.printState();

    scheduler.run();
    gScheduler = nullptr;
    bus.close();
    std::printf("\nStopped. Failed sends: %llu\n", static_cast<unsigned long long>(unit.failedSends()));
    return EXIT_SUCCESS;
}
