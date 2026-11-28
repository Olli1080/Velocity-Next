# Qt-free test harness for the disc extract planning logic.
# Standalone: cmake -S tests -B build-tests && cmake --build build-tests && ctest --test-dir build-tests
cmake_minimum_required(VERSION 3.20)
project(VelocityNextTests LANGUAGES CXX)

if(NOT TARGET discextractplan_tests)
  set(CMAKE_CXX_STANDARD 20)
  set(CMAKE_CXX_STANDARD_REQUIRED ON)
endif()

enable_testing()

add_executable(discextractplan_tests
  discextractplan_tests.cpp
  ${CMAKE_CURRENT_LIST_DIR}/../Velocity/discextractplan.cpp)
target_include_directories(discextractplan_tests PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/../Velocity
  ${CMAKE_CURRENT_LIST_DIR}/../XboxInternals/include)
add_test(NAME discextractplan COMMAND discextractplan_tests)
