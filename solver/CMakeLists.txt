cmake_minimum_required(VERSION 3.16)
project(wildfire_solver LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/W4)
else()
  add_compile_options(-Wall -Wextra -Wpedantic)
endif()

# Core model code, shared by the solver executable and the tests.
add_library(wildfire_core
  src/terrain.cpp
  src/probability.cpp
  src/travel_time.cpp
  src/json.cpp
  src/config.cpp
  src/io.cpp
  src/simulation_common.cpp
  src/simulation.cpp
  src/simulation_parallel.cpp
)
target_include_directories(wildfire_core PUBLIC include)

# OpenMP for the parallel version (--threads). Without it everything still
# builds, but the parallel version only runs 1 thread.
find_package(OpenMP)
if(OpenMP_CXX_FOUND)
  target_link_libraries(wildfire_core PUBLIC OpenMP::OpenMP_CXX)
else()
  message(WARNING "OpenMP not found: --threads will be limited to 1")
endif()

add_executable(wildfire_solver src/main.cpp)
target_link_libraries(wildfire_solver PRIVATE wildfire_core)

enable_testing()
add_executable(test_solver tests/test_solver.cpp)
target_link_libraries(test_solver PRIVATE wildfire_core)
add_test(NAME test_solver COMMAND test_solver)
