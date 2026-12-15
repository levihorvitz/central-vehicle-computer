// The car stage (ADR 0017): on the Raspberry Pi in the car, reads the vehicle with OBD-II through the CAN
// interface in real-vehicle mode (read-only: only diagnostic requests leave, SYS_SAFE_001), reads the GPS
// receiver, estimates the gear and logs every drive. Run by systemd with a watchdog (ADR 0018).
// Usage: drive_logger [CAN interface, default can0] [GPS device or "none", default /dev/serial0]
//                     [log directory, default drives] [GPS baud, default 9600]

#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string_view>

#include "app/system_config.hpp"
#include "app/vehicle_config.hpp"
#include "comm/can_bus.hpp"
#include "comm/can_rx_dispatcher.hpp"
#include "comm/can_rx_queue.hpp"
#include "comm/can_rx_thread.hpp"
#include "comm/interface_status.hpp"
#include "comm/socket_can_bus.hpp"
#include "common/version_option.hpp"
#include "core/scheduler.hpp"
#include "core/system_clock.hpp"
#include "diagnostics/system_wall_clock.hpp"
#include "drive_log/drive_log_writer.hpp"
#include "drive_log/drive_logger.hpp"
#include "gps/gps_receiver.hpp"
#include "gps/gps_status.hpp"
#include "platform/posix_serial_port.hpp"
#include "platform/systemd_watchdog.hpp"
#include "shared_buffer/status_entry.hpp"
#include "vehicle/gear_estimator.hpp"
#include "vehicle/obd_poller.hpp"
#include "vehicle/vehicle_values.hpp"

namespace {

using cvc::comm::CCanRxDispatcher;
using cvc::comm::CCanRxThread;
using cvc::comm::CInterfaceStatus;
using cvc::comm::CSocketCanBus;
using cvc::comm::EBusMode;
using cvc::comm::EOpenResult;
using cvc::comm::TCanRxQueue;
using cvc::core::CCyclicScheduler;
using cvc::core::CSystemClock;

constexpr const char* kDefaultInterface = "can0";
constexpr const char* kDefaultGpsDevice = "/dev/serial0";
constexpr const char* kDefaultLogDirectory = "drives";
constexpr unsigned int kDefaultGpsBaud = 9600U;

CCyclicScheduler* gScheduler = nullptr;

extern "C" void onStopSignal(int /*signal*/) {
    if (gScheduler != nullptr) {
        gScheduler->requestStop();
    }
}

unsigned long long toUll(std::uint64_t value) {
    return static_cast<unsigned long long>(value);
}

// Large objects with static storage, so they do not depend on the stack size.
TCanRxQueue gRxQueue;

}  // namespace

int main(int argc, char** argv) {
    if (cvc::apps::printVersionIfRequested("drive_logger", argc, argv)) {
        return EXIT_SUCCESS;
    }

    const char* const interfaceName = argc > 1 ? argv[1] : kDefaultInterface;
    const char* const gpsDevice = argc > 2 ? argv[2] : kDefaultGpsDevice;
    const char* const logDirectory = argc > 3 ? argv[3] : kDefaultLogDirectory;
    const auto gpsBaud = argc > 4 ? static_cast<unsigned int>(std::strtoul(argv[4], nullptr, 10)) : kDefaultGpsBaud;

    CSystemClock clock;
    const cvc::diagnostics::CSystemWallClock wallClock;
    CSocketCanBus bus(clock);
    CInterfaceStatus interfaceStatus;
    CCanRxThread rxThread(bus, gRxQueue, interfaceStatus);
    CCanRxDispatcher dispatcher(gRxQueue);
    cvc::shared_buffer::CStatusEntry<cvc::vehicle::SVehicleValues> values;
    cvc::vehicle::CObdPoller obd(clock, dispatcher, bus, values.writer());

    cvc::platform::CPosixSerialPort gpsPort;
    const bool hasGps = std::strcmp(gpsDevice, "none") != 0;
    if (hasGps && !gpsPort.open(gpsDevice, gpsBaud)) {
        // The logger runs without GPS; timestamps are then marked unsynchronised (SYS_TIME_002).
        std::fprintf(stderr, "warning: cannot open GPS device %s; logging without GPS\n", gpsDevice);
    }
    cvc::shared_buffer::CStatusEntry<cvc::gps::SGpsStatus> gps;
    cvc::gps::CGpsReceiver gpsReceiver(clock, hasGps ? &gpsPort : nullptr, gps.writer());

    const cvc::vehicle::CGearEstimator gearEstimator(cvc::app::kGearRatios);
    cvc::drive_log::CDriveLogWriter writer(logDirectory);
    cvc::drive_log::CDriveLogger driveLogger(clock, wallClock, values.reader(), gps.reader(), gearEstimator, writer);

    cvc::platform::CSystemdWatchdog watchdog = cvc::platform::CSystemdWatchdog::fromEnvironment(clock);
    CCyclicScheduler scheduler(clock, cvc::app::kCyclePeriod, &watchdog);

    if (!dispatcher.init() || !obd.init() || !gpsReceiver.init() || !driveLogger.init() ||
        !scheduler.registerTask(dispatcher) || !scheduler.registerTask(obd) || !scheduler.registerTask(gpsReceiver) ||
        !scheduler.registerTask(driveLogger)) {
        std::fprintf(stderr, "failed to initialise or register the tasks\n");
        return EXIT_FAILURE;
    }
    // Real-vehicle mode: the bus component sends nothing but OBD-II requests (SW_CAN_009).
    if (bus.open(interfaceName, EBusMode::kRealVehicle) != EOpenResult::kOpened) {
        std::fprintf(stderr, "cannot open CAN interface %s\n", interfaceName);
        return EXIT_FAILURE;
    }
    if (!rxThread.start() || !writer.start()) {
        std::fprintf(stderr, "cannot start the threads\n");
        rxThread.stop();
        bus.close();
        return EXIT_FAILURE;
    }

    gScheduler = &scheduler;
    std::signal(SIGINT, onStopSignal);
    std::signal(SIGTERM, onStopSignal);
    std::printf("Drive logger on %s, GPS %s, logs in %s; watchdog %s. Ctrl+C stops.\n", interfaceName,
                hasGps ? gpsDevice : "none", logDirectory, watchdog.enabled() ? "on" : "off (not run by systemd)");
    std::fflush(stdout);
    watchdog.notifyReady();
    scheduler.run();
    gScheduler = nullptr;
    watchdog.notifyStopping();

    driveLogger.finish();
    rxThread.stop();
    bus.close();
    writer.stop();

    std::printf(
        "Drives: %u; OBD requests %llu, timeouts %llu, not supported %llu, failed sends %llu; GPS fixes "
        "%llu, bad sentences %llu%s; lost records %llu, failed writes %llu; CAN bus-offs %llu\n",
        driveLogger.drives(), toUll(obd.requestsSent()), toUll(obd.timeouts()), toUll(obd.negativeResponses()),
        toUll(obd.failedSends()), toUll(gpsReceiver.validFixes()), toUll(gpsReceiver.badSentences()),
        gpsReceiver.portFailed() ? ", GPS port failed" : "", toUll(driveLogger.lostRecords()),
        toUll(writer.failedWrites()), toUll(bus.busOffCount()));
    return EXIT_SUCCESS;
}
