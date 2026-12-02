add_executable(scheduler_demo scheduler_demo/main.cpp)
target_link_libraries(scheduler_demo PRIVATE cvc_core)

add_executable(central_vehicle_computer central_vehicle_computer/main.cpp)
target_link_libraries(central_vehicle_computer PRIVATE cvc_managers cvc_diagnostics)

add_executable(diagnostic_tool diagnostic_tool/main.cpp)
target_link_libraries(diagnostic_tool PRIVATE cvc_diagnostics)

add_executable(simulated_brakes_unit simulated_brakes_unit/main.cpp)
target_link_libraries(simulated_brakes_unit PRIVATE cvc_simulation)

add_executable(simulated_engine_unit simulated_engine_unit/main.cpp)
target_link_libraries(simulated_engine_unit PRIVATE cvc_simulation)

add_executable(simulated_lighting_unit simulated_lighting_unit/main.cpp)
target_link_libraries(simulated_lighting_unit PRIVATE cvc_simulation)

add_executable(terminal_dashboard terminal_dashboard/main.cpp)
target_link_libraries(terminal_dashboard PRIVATE cvc_dashboard)

add_executable(web_dashboard web_dashboard/main.cpp)
target_link_libraries(web_dashboard PRIVATE cvc_dashboard)

add_executable(simulated_body_units simulated_body_units/main.cpp)
target_link_libraries(simulated_body_units PRIVATE cvc_simulation)

add_executable(drive_logger drive_logger/main.cpp)
target_link_libraries(drive_logger PRIVATE cvc_car cvc_diagnostics cvc_platform)

add_executable(simulated_obd_ecu simulated_obd_ecu/main.cpp)
target_link_libraries(simulated_obd_ecu PRIVATE cvc_simulation cvc_diagnostics)

# Every program has --version (apps/common/version_option.hpp) and goes into the release package (ADR 0019).
set(CVC_PROGRAMS
    central_vehicle_computer
    diagnostic_tool
    drive_logger
    scheduler_demo
    simulated_body_units
    simulated_brakes_unit
    simulated_engine_unit
    simulated_lighting_unit
    simulated_obd_ecu
    terminal_dashboard
    web_dashboard
)
foreach(program IN LISTS CVC_PROGRAMS)
    target_include_directories(${program} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(${program} PRIVATE cvc_version)
endforeach()
install(TARGETS ${CVC_PROGRAMS} RUNTIME DESTINATION bin)
