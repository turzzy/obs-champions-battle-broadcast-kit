# Host-only unit tests for the OBS-independent core (no OBS, Qt or network needed).
cmake_minimum_required(VERSION 3.20)
project(pokemon_broadcast_kit_core_tests CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(SQLite3 REQUIRED)

set(CORE_DIR "${CMAKE_CURRENT_LIST_DIR}/../../src/core")
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS "${CORE_DIR}/*.cpp")
add_library(pbk_core_host STATIC ${CORE_SOURCES})
target_include_directories(pbk_core_host PUBLIC "${CORE_DIR}")
target_link_libraries(pbk_core_host PUBLIC $<IF:$<TARGET_EXISTS:SQLite3::SQLite3>,SQLite3::SQLite3,SQLite::SQLite3>)
target_compile_options(pbk_core_host PRIVATE -Wall -Wextra)

file(GLOB TEST_SOURCES CONFIGURE_DEPENDS "${CMAKE_CURRENT_LIST_DIR}/*.cpp")
add_executable(pbk_unit_tests ${TEST_SOURCES})
target_link_libraries(pbk_unit_tests PRIVATE pbk_core_host)
target_compile_options(pbk_unit_tests PRIVATE -Wall -Wextra -Wno-unused-parameter)

enable_testing()
add_test(NAME core_unit_tests COMMAND pbk_unit_tests)

# v0.11: runs the team-preview analysis over raw frames from stdin (recordings piped through ffmpeg).
# The recording tools stay in the development repository; the public source has no tools/selection.
set(SELECTION_TOOLS "${CMAKE_CURRENT_LIST_DIR}/../../tools/selection")
if(EXISTS "${SELECTION_TOOLS}/scan.cpp")
  add_executable(pbk_selection_scan "${SELECTION_TOOLS}/scan.cpp")
  target_link_libraries(pbk_selection_scan PRIVATE pbk_core_host)
  add_executable(pbk_selection_title_check "${SELECTION_TOOLS}/title_negatives.cpp")
  target_link_libraries(pbk_selection_title_check PRIVATE pbk_core_host)
endif()
