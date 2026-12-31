cmake_minimum_required(VERSION 3.12)
project(CHEMISTRY LANGUAGES C CXX)

include(GNUInstallDirs)
if(NOT DEFINED CMAKE_INSTALL_INCLUDEDIR)
  set(CMAKE_INSTALL_INCLUDEDIR "include")
endif()

add_library(chemistry INTERFACE)
target_include_directories(chemistry INTERFACE
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)

add_library(chemistry_particle_simulation STATIC
  src/lithium_particle_simulator.cpp
)
target_include_directories(chemistry_particle_simulation PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<INSTALL_INTERFACE:include>
)
target_link_libraries(chemistry_particle_simulation PUBLIC chemistry)
target_compile_features(chemistry_particle_simulation PUBLIC cxx_std_17)

install(DIRECTORY include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(TARGETS chemistry)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests")
  enable_testing()
  add_executable(test_chemistry
    tests/test_periodic_table.cpp
  )
  target_include_directories(test_chemistry PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
  target_link_libraries(test_chemistry PRIVATE chemistry)
  add_test(NAME chemistry::periodic_table COMMAND test_chemistry)

  add_executable(test_lithium_particle_simulator
    tests/test_lithium_particle_simulator.cpp
  )
  target_link_libraries(test_lithium_particle_simulator PRIVATE chemistry_particle_simulation)
  add_test(NAME chemistry::lithium_particle_simulator COMMAND test_lithium_particle_simulator)
endif()
