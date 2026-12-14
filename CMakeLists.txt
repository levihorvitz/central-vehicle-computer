cmake_minimum_required(VERSION 3.25)

project(central_vehicle_computer VERSION 0.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(CVC_WERROR "Treat compiler warnings as errors" OFF)
set(CVC_SANITIZER "" CACHE STRING "Sanitizers to build with, e.g. address,undefined or thread")
option(CVC_COVERAGE "Build with gcov instrumentation for a coverage report" OFF)

add_library(cvc_options INTERFACE)
target_compile_options(cvc_options INTERFACE
    -Wall
    -Wextra
    -Wpedantic
    -Wshadow
    -Wnon-virtual-dtor
    -Wold-style-cast
    -Woverloaded-virtual
    $<$<BOOL:${CVC_WERROR}>:-Werror>
)

if(CVC_SANITIZER)
    target_compile_options(cvc_options INTERFACE -fsanitize=${CVC_SANITIZER} -fno-omit-frame-pointer)
    target_link_options(cvc_options INTERFACE -fsanitize=${CVC_SANITIZER})
endif()

if(CVC_COVERAGE)
    target_compile_options(cvc_options INTERFACE --coverage)
    target_link_options(cvc_options INTERFACE --coverage)
endif()

# The version, set once in project() above (ADR 0019), built into every program as app/version.hpp.
configure_file(cmake/version.hpp.in ${CMAKE_BINARY_DIR}/generated/app/version.hpp @ONLY)
add_library(cvc_version INTERFACE)
target_include_directories(cvc_version INTERFACE ${CMAKE_BINARY_DIR}/generated)

find_package(Threads REQUIRED)

add_library(cvc_core
    src/core/scheduler.cpp
    src/core/system_clock.cpp
)
target_include_directories(cvc_core PUBLIC include)
target_link_libraries(cvc_core PUBLIC cvc_options)

add_library(cvc_comm
    src/comm/can_rx_dispatcher.cpp
    src/comm/can_rx_thread.cpp
    src/comm/crc8.cpp
    src/comm/e2e.cpp
    src/comm/e2e_receiver.cpp
    src/comm/e2e_sender.cpp
    src/comm/interface_status.cpp
    src/comm/message_codec.cpp
    src/comm/socket_can_bus.cpp
)
target_include_directories(cvc_comm PUBLIC include)
target_link_libraries(cvc_comm PUBLIC cvc_options Threads::Threads)

add_library(cvc_shared_buffer INTERFACE)
target_include_directories(cvc_shared_buffer INTERFACE include)
target_link_libraries(cvc_shared_buffer INTERFACE cvc_options)

add_library(cvc_faults
    src/faults/fault_debouncer.cpp
)
target_include_directories(cvc_faults PUBLIC include)
target_link_libraries(cvc_faults PUBLIC cvc_core)

add_library(cvc_managers
    src/managers/air_conditioning_manager.cpp
    src/managers/battery_manager.cpp
    src/managers/brakes_manager.cpp
    src/managers/dashboard_manager.cpp
    src/managers/doors_manager.cpp
    src/managers/engine_manager.cpp
    src/managers/health_monitor.cpp
    src/managers/lighting_manager.cpp
    src/managers/manager_base.cpp
    src/managers/system_health_counters.cpp
    src/managers/vehicle_state_manager.cpp
)
target_include_directories(cvc_managers PUBLIC include)
target_link_libraries(cvc_managers PUBLIC cvc_comm cvc_core cvc_faults cvc_shared_buffer)

add_library(cvc_diagnostics
    src/diagnostics/checksummed_text.cpp
    src/diagnostics/diagnostic_client.cpp
    src/diagnostics/diagnostic_server.cpp
    src/diagnostics/dtc.cpp
    src/diagnostics/initiated_bit_runner.cpp
    src/diagnostics/dtc_file.cpp
    src/diagnostics/dtc_recorder.cpp
    src/diagnostics/dtc_store.cpp
    src/diagnostics/dtc_writer.cpp
    src/diagnostics/fault_configuration.cpp
    src/diagnostics/system_wall_clock.cpp
)
target_include_directories(cvc_diagnostics PUBLIC include)
target_link_libraries(cvc_diagnostics PUBLIC cvc_comm cvc_core cvc_faults cvc_shared_buffer Threads::Threads)

# The central vehicle computer: every component of the system, wired together (docs/design/main.md).
add_library(cvc_app
    src/app/central_vehicle_computer.cpp
    src/app/detail/unit_fault_dtcs.cpp
)
target_include_directories(cvc_app PUBLIC include)
target_link_libraries(cvc_app PUBLIC cvc_managers cvc_diagnostics)

# Test environment: simulated vehicle units.
add_library(cvc_simulation
    src/simulation/simulated_air_conditioning_unit.cpp
    src/simulation/simulated_battery_unit.cpp
    src/simulation/simulated_bit_listener.cpp
    src/simulation/simulated_brakes_unit.cpp
    src/simulation/simulated_doors_unit.cpp
    src/simulation/simulated_engine_unit.cpp
    src/simulation/simulated_lighting_unit.cpp
    src/simulation/simulated_obd_ecu.cpp
)
target_include_directories(cvc_simulation PUBLIC include)
target_link_libraries(cvc_simulation PUBLIC cvc_comm cvc_core)

# The car stage: OBD-II on the real vehicle, GPS, gear estimation and the drive log (ADR 0017).
add_library(cvc_car
    src/drive_log/drive_log_format.cpp
    src/drive_log/drive_log_writer.cpp
    src/drive_log/drive_logger.cpp
    src/gps/gps_receiver.cpp
    src/gps/nmea.cpp
    src/gps/nmea_line_reader.cpp
    src/vehicle/gear_estimator.cpp
    src/vehicle/obd_poller.cpp
    src/vehicle/request_rate_limiter.cpp
)
target_include_directories(cvc_car PUBLIC include)
target_link_libraries(cvc_car PUBLIC cvc_comm cvc_core cvc_shared_buffer Threads::Threads)

# Operating-system services: the serial port and the systemd watchdog (ADR 0018).
add_library(cvc_platform
    src/platform/posix_serial_port.cpp
    src/platform/systemd_watchdog.cpp
)
target_include_directories(cvc_platform PUBLIC include)
target_link_libraries(cvc_platform PUBLIC cvc_core)

# The dashboard unit: the terminal and the web dashboard.
add_library(cvc_dashboard
    src/dashboard/dashboard_model.cpp
    src/dashboard/event_stream_server.cpp
    src/dashboard/terminal_view.cpp
    src/dashboard/text_buffer.cpp
    src/dashboard/view_text.cpp
    src/dashboard/web_page.cpp
    src/dashboard/web_view.cpp
)
target_include_directories(cvc_dashboard PUBLIC include)
target_link_libraries(cvc_dashboard PUBLIC cvc_comm cvc_core cvc_diagnostics)

add_subdirectory(apps)

# The release package (ADR 0019): the programs in bin/ and the README, as a .tar.gz.
# Built by the release workflow with: cpack --config build/CPackConfig.cmake
install(FILES README.md DESTINATION share/doc/${PROJECT_NAME})
install(FILES config/faults.cfg DESTINATION share/${PROJECT_NAME})
set(CPACK_GENERATOR TGZ)
set(CPACK_PACKAGE_FILE_NAME ${PROJECT_NAME}-${PROJECT_VERSION}-linux-${CMAKE_SYSTEM_PROCESSOR})
include(CPack)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
endif()
