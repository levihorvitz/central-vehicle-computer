include(FetchContent)

FetchContent_Declare(
    googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.15.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
    SYSTEM
    FIND_PACKAGE_ARGS NAMES GTest
)
# GoogleTest is for the tests only: keep it out of the release package (ADR 0019).
set(INSTALL_GTEST OFF)
FetchContent_MakeAvailable(googletest)

include(GoogleTest)

add_executable(core_tests
    core/fake_clock_test.cpp
    core/scheduler_test.cpp
    core/system_clock_test.cpp
    core/spsc_ring_buffer_test.cpp
    support/allocation_counter.cpp
)
target_include_directories(core_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(core_tests PRIVATE cvc_core GTest::gtest_main)

gtest_discover_tests(core_tests)

add_executable(comm_tests
    comm/can_bus_contract_test.cpp
    comm/can_rx_dispatcher_test.cpp
    comm/can_rx_queue_test.cpp
    comm/can_rx_thread_test.cpp
    comm/crc8_test.cpp
    comm/e2e_receiver_test.cpp
    comm/e2e_sender_test.cpp
    comm/fake_can_bus_test.cpp
    comm/interface_status_test.cpp
    comm/message_codec_test.cpp
    comm/message_sender_test.cpp
    fakes/fake_can_bus.cpp
    support/allocation_counter.cpp
)
target_include_directories(comm_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(comm_tests PRIVATE cvc_comm cvc_core GTest::gtest_main)
gtest_discover_tests(comm_tests NO_PRETTY_VALUES)

add_executable(shared_buffer_tests
    shared_buffer/event_entry_test.cpp
    shared_buffer/status_entry_test.cpp
    support/allocation_counter.cpp
)
target_include_directories(shared_buffer_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(shared_buffer_tests PRIVATE cvc_shared_buffer GTest::gtest_main)
gtest_discover_tests(shared_buffer_tests)

add_executable(fault_tests
    faults/fault_debouncer_test.cpp
    support/allocation_counter.cpp
)
target_include_directories(fault_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(fault_tests PRIVATE cvc_faults GTest::gtest_main)
gtest_discover_tests(fault_tests)

add_executable(diagnostics_tests
    diagnostics/checksummed_text_test.cpp
    diagnostics/diagnostic_client_test.cpp
    diagnostics/diagnostic_server_self_test_test.cpp
    diagnostics/diagnostic_server_test.cpp
    diagnostics/dtc_file_test.cpp
    diagnostics/dtc_recorder_test.cpp
    diagnostics/dtc_store_test.cpp
    diagnostics/dtc_writer_test.cpp
    diagnostics/fault_configuration_test.cpp
    diagnostics/initiated_bit_chain_test.cpp
    diagnostics/initiated_bit_runner_test.cpp
    fakes/fake_can_bus.cpp
    support/allocation_counter.cpp
)
target_include_directories(diagnostics_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(diagnostics_tests PRIVATE cvc_diagnostics cvc_managers cvc_simulation GTest::gtest_main)
gtest_discover_tests(diagnostics_tests NO_PRETTY_VALUES)

add_executable(manager_tests
    fakes/fake_can_bus.cpp
    managers/air_conditioning_manager_test.cpp
    managers/battery_manager_test.cpp
    managers/brakes_manager_test.cpp
    managers/dashboard_manager_test.cpp
    managers/doors_manager_test.cpp
    managers/engine_manager_test.cpp
    managers/health_monitor_test.cpp
    managers/lighting_manager_test.cpp
    managers/manager_base_test.cpp
    managers/vehicle_state_manager_test.cpp
    support/allocation_counter.cpp
)
target_include_directories(manager_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(manager_tests PRIVATE cvc_managers GTest::gtest_main)
gtest_discover_tests(manager_tests)

add_executable(dashboard_tests
    dashboard/dashboard_model_test.cpp
    dashboard/event_stream_server_test.cpp
    dashboard/terminal_view_test.cpp
    dashboard/text_buffer_test.cpp
    dashboard/web_view_test.cpp
    support/allocation_counter.cpp
)
target_include_directories(dashboard_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(dashboard_tests PRIVATE cvc_dashboard GTest::gtest_main)
gtest_discover_tests(dashboard_tests NO_PRETTY_VALUES)

add_executable(car_tests
    drive_log/drive_log_format_test.cpp
    drive_log/drive_log_writer_test.cpp
    drive_log/drive_logger_test.cpp
    fakes/fake_can_bus.cpp
    gps/gps_receiver_test.cpp
    gps/nmea_test.cpp
    platform/systemd_watchdog_test.cpp
    support/allocation_counter.cpp
    vehicle/gear_estimator_test.cpp
    vehicle/obd_pids_test.cpp
    vehicle/obd_poller_test.cpp
    vehicle/request_rate_limiter_test.cpp
)
target_include_directories(car_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(car_tests PRIVATE cvc_car cvc_platform cvc_simulation GTest::gtest_main)
gtest_discover_tests(car_tests)

add_executable(simulation_tests
    fakes/fake_can_bus.cpp
    simulation/simulated_brakes_unit_test.cpp
    simulation/simulated_engine_unit_test.cpp
    simulation/simulated_body_units_test.cpp
    simulation/simulated_lighting_unit_test.cpp
)
target_include_directories(simulation_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(simulation_tests PRIVATE cvc_simulation GTest::gtest_main)
gtest_discover_tests(simulation_tests NO_PRETTY_VALUES)

# Software-in-the-loop: the whole central computer with the simulated units, in the fake clock's time
# (docs/design/sil_test.md).
add_executable(app_tests
    app/fault_table_test.cpp
)
target_include_directories(app_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(app_tests PRIVATE CVC_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_link_libraries(app_tests PRIVATE cvc_app GTest::gtest_main)
gtest_discover_tests(app_tests)

add_executable(sil_tests
    fakes/fake_can_bus.cpp
    sil/central_vehicle_computer_sil_test.cpp
    sil/sil_can_bus.cpp
    sil/sil_vehicle.cpp
)
target_include_directories(sil_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sil_tests PRIVATE cvc_app cvc_simulation GTest::gtest_main)
gtest_discover_tests(sil_tests)

add_executable(socketcan_tests
    comm/can_bus_contract_test.cpp
    comm/socket_can_bus_test.cpp
    support/allocation_counter.cpp
)
target_include_directories(socketcan_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(socketcan_tests PRIVATE cvc_comm GTest::gtest_main)
gtest_discover_tests(socketcan_tests NO_PRETTY_VALUES PROPERTIES RESOURCE_LOCK vcan0)
