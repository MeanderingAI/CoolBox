cmake_minimum_required(VERSION 3.13)
project(battery_simulator LANGUAGES CXX)

add_executable(battery_simulator
    cnc/main.cpp
    cnc/script_parser.cpp
    cnc/simulator.cpp
    cnc/random_test.cpp
)

target_link_libraries(battery_simulator PRIVATE
    battery
    chemistry_particle_simulation
    cli_tools
    optimization_factory
)

target_include_directories(battery_simulator PRIVATE
    ${CMAKE_SOURCE_DIR}/_deliverables/libraries/groups/sim_group/ELECTRONICS/battery/include
    ${CMAKE_SOURCE_DIR}/_deliverables/libraries/groups/cool_car/OPT/headers
    ${CMAKE_SOURCE_DIR}/_deliverables/libraries/groups/cool_car/OPT/optimization_factory/headers
    ${CMAKE_SOURCE_DIR}/_deliverables/libraries/groups/cool_car/OPT/genetic_search/headers
    ${CMAKE_SOURCE_DIR}/_deliverables/libraries/groups/cool_car/OPT/hill_climbing/headers
    ${CMAKE_SOURCE_DIR}/_deliverables/libraries/groups/cool_car/OPT/simulated_annealing/headers
)

target_compile_features(battery_simulator PRIVATE cxx_std_17)
