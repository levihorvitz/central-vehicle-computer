// A simulated engine control unit answering OBD-II requests on vcan0, so the drive logger can run without
// the car: scripts/setup_vcan.sh, then this, then ./build/apps/drive_logger vcan0 none drives.
// Keys: e starts or stops the engine, + and - change the speed by 10 km/h, 1 to 5 select the gear, q quits.

#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string_view>

#include <unistd.h>

#include "app/system_config.hpp"
#include "app/vehicle_config.hpp"
#include "comm/can_bus.hpp"
#include "comm/socket_can_bus.hpp"
#include "common/raw_terminal.hpp"
#include "common/version_option.hpp"
#include "core/scheduler.hpp"
#include "core/system_clock.hpp"
#include "core/task.hpp"
#include "diagnostics/dtc.hpp"
#include "simulation/simulated_obd_ecu.hpp"

namespace {

using cvc::apps::CRawTerminal;
using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::core::CCyclicScheduler;
using cvc::core::CSystemClock;
using cvc::core::ITask;
using cvc::simulation::CSimulatedObdEcu;

constexpr std::string_view kDefaultInterface = "vcan0";
constexpr float kSpeedStepKmh = 10.0F;
constexpr float kMaxSpeedKmh = 200.0F;

CCyclicScheduler* gScheduler = nullptr;

extern "C" void onStopSignal(int /*signal*/) {
    if (gScheduler != nullptr) {
        gScheduler->requestStop();
    }
}

class CKeyboardTask final : public ITask {
public:
    CKeyboardTask(CSimulatedObdEcu& ecu, CCyclicScheduler& scheduler) : ecu_(ecu), scheduler_(scheduler) {}

    [[nodiscard]]
    bool init() noexcept override {
        return true;
    }

    void step() override {
        char key = 0;
        bool changed = false;
        while (::read(STDIN_FILENO, &key, 1) == 1) {
            changed = true;
            if (key == 'e') {
                ecu_.setEngineRunning(!ecu_.engineRunning());
            } else if (key == '+' || key == '-') {
                const float speed = ecu_.speedKmh() + (key == '+' ? kSpeedStepKmh : -kSpeedStepKmh);
                ecu_.setSpeedKmh(std::clamp(speed, 0.0F, kMaxSpeedKmh));
            } else if (key >= '1' && key <= '5') {
                ecu_.setGear(static_cast<std::size_t>(key - '0'));
            } else if (key == 'q') {
                scheduler_.requestStop();
            } else {
                changed = false;
            }
        }
        if (changed || ++steps_ >= kStepsPerPrint) {
            printState();
            steps_ = 0U;
        }
    }

    void printState() const {
        std::printf("\rEngine %-3s  %3.0f km/h  gear %zu  %5.0f rpm  coolant %3.0f degC  %4.1f V  answered %llu ",
                    ecu_.engineRunning() ? "on" : "off", static_cast<double>(ecu_.speedKmh()), ecu_.gear(),
                    static_cast<double>(ecu_.engineSpeedRpm()), static_cast<double>(ecu_.coolantTempDegC()),
                    static_cast<double>(ecu_.moduleVoltageV()),
                    static_cast<unsigned long long>(ecu_.requestsAnswered()));
        std::fflush(stdout);
    }

private:
    static constexpr unsigned int kStepsPerPrint = 50U;

    CSimulatedObdEcu& ecu_;
    CCyclicScheduler& scheduler_;
    unsigned int steps_ = 0U;
};

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("simulated_obd_ecu", argc, argv)) {
        return EXIT_SUCCESS;
    }

    const std::string_view interfaceName = argc > 1 ? std::string_view(argv[1]) : kDefaultInterface;

    CSystemClock clock;
    CSocketCanBus bus(clock);
    CSimulatedObdEcu ecu(bus, cvc::app::kGearRatios);
    ecu.setStoredDtc(0U, cvc::diagnostics::makeDtc('P', 0x0420U));  // Two codes for diagnostic_tool vehicle-dtcs.
    ecu.setStoredDtc(1U, cvc::diagnostics::makeDtc('P', 0x0171U));
    CCyclicScheduler scheduler(clock, cvc::app::kCyclePeriod);
    CKeyboardTask keyboard(ecu, scheduler);

    const CRawTerminal terminal;
    if (!terminal.isActive()) {
        std::fprintf(stderr, "warning: stdin is not a terminal; keys are not read\n");
    }
    if ((terminal.isActive() && (!keyboard.init() || !scheduler.registerTask(keyboard))) || !ecu.init() ||
        !scheduler.registerTask(ecu)) {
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
    std::printf("Simulated OBD-II engine control unit on %.*s. e: engine on/off, +/-: speed, 1-5: gear, q: quit.\n",
                static_cast<int>(interfaceName.size()), interfaceName.data());

    scheduler.run();
    gScheduler = nullptr;
    bus.close();
    std::printf("\n");
    return EXIT_SUCCESS;
}
