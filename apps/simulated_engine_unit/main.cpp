// The engine unit of the simulated car, as a separate process on the CAN bus.
// Keys: e starts or stops the engine, + and - change the engine speed, h makes the coolant hot or normal,
// f reports an engine fault or clears it, b makes the self-test fail or pass, s stops or resumes sending,
// q quits.

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include <unistd.h>

#include "app/system_config.hpp"
#include "comm/can_bus.hpp"
#include "comm/message_codec.hpp"
#include "comm/socket_can_bus.hpp"
#include "common/raw_terminal.hpp"
#include "common/version_option.hpp"
#include "core/scheduler.hpp"
#include "core/system_clock.hpp"
#include "core/task.hpp"
#include "simulation/simulated_engine_unit.hpp"

namespace {

using cvc::apps::CRawTerminal;
using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EEngineState;
using cvc::comm::EOpenResult;
using cvc::core::CCyclicScheduler;
using cvc::core::CSystemClock;
using cvc::core::ITask;
using cvc::simulation::CSimulatedEngineUnit;

constexpr std::string_view kDefaultInterface = "vcan0";

constexpr float kIdleSpeedRpm = 800.0F;
constexpr float kMaxSpeedRpm = 7000.0F;
constexpr float kSpeedStepRpm = 500.0F;
constexpr float kAmbientTempDegC = 20.0F;
constexpr float kNormalTempDegC = 90.0F;
constexpr float kHotTempDegC = 120.0F;

CCyclicScheduler* gScheduler = nullptr;

extern "C" void onStopSignal(int /*signal*/) {
    if (gScheduler != nullptr) {
        gScheduler->requestStop();
    }
}

const char* stateText(EEngineState state) noexcept {
    switch (state) {
        case EEngineState::kOff:
            return "off";
        case EEngineState::kRunning:
            return "running";
        case EEngineState::kFault:
            return "FAULT";
    }
    return "?";
}

// Reads the keys pressed since the last cycle and applies them to the unit.
class CKeyboardTask final : public ITask {
public:
    CKeyboardTask(CSimulatedEngineUnit& unit, CCyclicScheduler& scheduler) : unit_(unit), scheduler_(scheduler) {}

    [[nodiscard]]
    bool init() noexcept override {
        return true;
    }

    void step() override {
        char key = 0;
        bool changed = false;
        while (::read(STDIN_FILENO, &key, 1) == 1) {
            changed = apply(key) || changed;
        }
        if (changed) {
            printState();
        }
    }

    void printState() const {
        std::printf("\rEngine: %-7s  %4.0f rpm  coolant %3.0f degC  BIT: %-4s  Sending ENGINE_STATUS: %-3s ",
                    stateText(unit_.engineState()), static_cast<double>(unit_.engineSpeedRpm()),
                    static_cast<double>(unit_.coolantTempDegC()), unit_.isSelfTestFailing() ? "FAIL" : "ok",
                    unit_.isSending() ? "yes" : "NO");
        std::fflush(stdout);
    }

private:
    // Applies one key; returns true if the unit changed.
    bool apply(char key) {
        const bool off = unit_.engineState() == EEngineState::kOff;
        switch (key) {
            case 'e':
                unit_.setEngineState(off ? EEngineState::kRunning : EEngineState::kOff);
                unit_.setEngineSpeedRpm(off ? kIdleSpeedRpm : 0.0F);
                unit_.setCoolantTempDegC(off ? kNormalTempDegC : kAmbientTempDegC);
                return true;
            case '+':
            case '-':
                if (off) {
                    return false;
                }
                unit_.setEngineSpeedRpm(
                    std::clamp(unit_.engineSpeedRpm() + (key == '+' ? kSpeedStepRpm : -kSpeedStepRpm), kIdleSpeedRpm,
                               kMaxSpeedRpm));
                return true;
            case 'h':
                unit_.setCoolantTempDegC(unit_.coolantTempDegC() < kHotTempDegC ? kHotTempDegC : kNormalTempDegC);
                return true;
            case 'f':
                if (off) {
                    return false;
                }
                unit_.setEngineState(unit_.engineState() == EEngineState::kFault ? EEngineState::kRunning
                                                                                 : EEngineState::kFault);
                return true;
            case 'b':
                unit_.setSelfTestFailing(!unit_.isSelfTestFailing());
                return true;
            case 's':
                unit_.setSending(!unit_.isSending());
                return true;
            case 'q':
                scheduler_.requestStop();
                return false;
            default:
                return false;
        }
    }

    CSimulatedEngineUnit& unit_;
    CCyclicScheduler& scheduler_;
};

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("simulated_engine_unit", argc, argv)) {
        return EXIT_SUCCESS;
    }

    const std::string_view interfaceName = argc > 1 ? std::string_view(argv[1]) : kDefaultInterface;

    CSystemClock clock;
    CSocketCanBus bus(clock);
    CSimulatedEngineUnit unit(bus);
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
        "Simulated engine unit on %.*s. e: start/stop, +/-: speed, h: hot/normal coolant, f: fault, "
        "b: fail/pass self-test, s: stop/resume sending, q: quit.\n",
        static_cast<int>(interfaceName.size()), interfaceName.data());
    keyboard.printState();

    scheduler.run();
    gScheduler = nullptr;
    bus.close();
    std::printf("\nStopped. Failed sends: %llu\n", static_cast<unsigned long long>(unit.failedSends()));
    return EXIT_SUCCESS;
}
