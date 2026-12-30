cmake_minimum_required(VERSION 3.13)
project(chemistry_simulator LANGUAGES CXX)

add_executable(chemistry_simulator
    cnc/main.cpp
)

target_link_libraries(chemistry_simulator PRIVATE chemistry_particle_simulation)
target_compile_features(chemistry_simulator PRIVATE cxx_std_17)
