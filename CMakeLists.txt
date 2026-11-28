cmake_minimum_required(VERSION 3.20)
project(tpms CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
  add_compile_options(-Wall -Wextra -Werror)
endif()

add_library(tpms_core STATIC
  core/src/protocol.cpp
  core/src/state.cpp
  core/src/report.cpp
  core/src/diagnostic.cpp
  core/src/diag_session.cpp
  core/src/wheels.cpp
  core/src/registry.cpp
  core/src/assignment_store.cpp
  core/src/sightings.cpp
  core/src/display.cpp
  core/src/ui_controller.cpp
)
target_include_directories(tpms_core PUBLIC core/include)

enable_testing()

add_subdirectory(apps/tpms_replay)
add_subdirectory(apps/tpms_preview)
add_subdirectory(tests/host)
