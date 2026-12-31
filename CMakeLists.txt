cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

# The dock, hotkeys and frontend events need the frontend API and Qt; both are required for this plugin.
option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)
# Optional: directory holding the SQLite amalgamation (sqlite3.c / sqlite3.h) when no system SQLite is found.
set(PBK_SQLITE_AMALGAMATION_DIR "" CACHE PATH "SQLite amalgamation directory (used when SQLite3 is not found)")

if(NOT ENABLE_FRONTEND_API OR NOT ENABLE_QT)
  message(FATAL_ERROR "obs-champions-battle-broadcast-kit needs ENABLE_FRONTEND_API=ON and ENABLE_QT=ON")
endif()

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

find_package(obs-frontend-api REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)

find_package(Qt6 REQUIRED COMPONENTS Widgets Core Gui)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)
target_compile_options(
  ${CMAKE_PROJECT_NAME}
  PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
)
set_target_properties(${CMAKE_PROJECT_NAME} PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON)

# Qt 6.8's OpenGL wrapper links the AGL framework, which newer macOS SDKs no longer ship.
if(APPLE AND TARGET WrapOpenGL::WrapOpenGL)
  get_target_property(_pbk_gl_links WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
  list(FILTER _pbk_gl_links EXCLUDE REGEX "AGL")
  set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES INTERFACE_LINK_LIBRARIES "${_pbk_gl_links}")
endif()

# SQLite: the platform library (macOS SDK / Linux packages) or a local amalgamation.
find_package(SQLite3 QUIET)
if(NOT SQLite3_FOUND AND NOT PBK_SQLITE_AMALGAMATION_DIR)
  # Windows has no system SQLite: the official amalgamation is downloaded once and checked against the
  # SHA3-256 published on https://sqlite.org/download.html.
  include(FetchContent)
  FetchContent_Declare(
    pbk_sqlite_amalgamation
    URL https://sqlite.org/2026/sqlite-amalgamation-3550000.zip
    URL_HASH SHA3_256=d1ae05ff834bde94ce8d795034d3727ea12fae09711b96703539ba580b824214
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  FetchContent_MakeAvailable(pbk_sqlite_amalgamation)
  set(PBK_SQLITE_AMALGAMATION_DIR "${pbk_sqlite_amalgamation_SOURCE_DIR}")
endif()
if(SQLite3_FOUND)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE $<IF:$<TARGET_EXISTS:SQLite3::SQLite3>,SQLite3::SQLite3,SQLite::SQLite3>)
elseif(PBK_SQLITE_AMALGAMATION_DIR)
  add_library(pbk_sqlite3 STATIC "${PBK_SQLITE_AMALGAMATION_DIR}/sqlite3.c")
  target_include_directories(pbk_sqlite3 PUBLIC "${PBK_SQLITE_AMALGAMATION_DIR}")
  target_compile_definitions(pbk_sqlite3 PRIVATE SQLITE_THREADSAFE=1 SQLITE_DEFAULT_FOREIGN_KEYS=1)
  set_target_properties(pbk_sqlite3 PROPERTIES POSITION_INDEPENDENT_CODE ON)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE pbk_sqlite3)
else()
  message(FATAL_ERROR "SQLite3 not found. Install it or set PBK_SQLITE_AMALGAMATION_DIR.")
endif()

target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE PLUGIN_VERSION="${_version}")
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/core/db.cpp
    src/core/hash.cpp
    src/core/challenge-clock.cpp
    src/core/challenge-clock.hpp
    src/core/chat.cpp
    src/core/chat.hpp
    src/core/i18n.cpp
    src/core/json.cpp
    src/core/legacy-config.cpp
    src/core/legacy-config.hpp
    src/core/protection.cpp
    src/core/record.cpp
    src/core/schema.cpp
    src/core/selection.cpp
    src/core/opponent.cpp
    src/core/sessions.cpp
    src/core/summary.cpp
    src/core/text.cpp
    src/core/tournament.cpp
    src/core/vendor_api.cpp
    src/plugin/battle-history.cpp
    src/plugin/battle-history.hpp
    src/plugin/chat-source.cpp
    src/plugin/chat-source.hpp
    src/plugin/commands.cpp
    src/plugin/commands.hpp
    src/plugin/deck-keys.cpp
    src/plugin/deck-keys.hpp
    src/plugin/events.cpp
    src/plugin/game-view.cpp
    src/plugin/game-view.hpp
    src/plugin/hotkeys.cpp
    src/plugin/integration.hpp
    src/plugin/kit.cpp
    src/plugin/kit.hpp
    src/plugin/obs-util.cpp
    src/plugin/obs-util.hpp
    src/plugin/overlays.cpp
    src/plugin/overlays.hpp
    src/plugin/selection-service.cpp
    src/plugin/selection-service.hpp
    src/plugin/selection-sources.cpp
    src/plugin/selection-sources.hpp
    src/plugin/theme.cpp
    src/plugin/theme.hpp
    src/plugin/vendor.cpp
    src/plugin/ui/display.cpp
    src/plugin/ui/dock.cpp
    src/plugin/ui/dock.hpp
    src/plugin/ui/personal-tab.cpp
    src/plugin/ui/setup-tab.cpp
    src/plugin/ui/summary-tab.cpp
    src/plugin/ui/tournament-tab.cpp
    src/plugin-main.cpp
)

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})

target_add_resource(${CMAKE_PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
target_add_resource(${CMAKE_PROJECT_NAME} "${CMAKE_CURRENT_SOURCE_DIR}/THIRD-PARTY-NOTICES.md")
