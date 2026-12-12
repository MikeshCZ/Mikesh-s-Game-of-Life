cmake_minimum_required(VERSION 3.25)
project(Mikesh-s-Game-of-Life LANGUAGES C CXX)

# Standard C++
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Default to an optimized build (the 3D simulation is far too slow at -O0)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

# ---------------------------------------------------------------------------
# raylib
# By default a pinned raylib version is downloaded and built together with the
# game, so macOS and Windows builds are identical. Set USE_SYSTEM_RAYLIB=ON to
# use an installed raylib instead (e.g. from Homebrew or MSYS2).
# ---------------------------------------------------------------------------
option(USE_SYSTEM_RAYLIB "Use an installed raylib instead of downloading it" OFF)
set(RAYLIB_VERSION 6.2)

if(USE_SYSTEM_RAYLIB)
    find_package(raylib ${RAYLIB_VERSION} REQUIRED)
else()
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)
    FetchContent_Declare(
        raylib
        URL https://github.com/raysan5/raylib/archive/refs/tags/${RAYLIB_VERSION}.tar.gz
        DOWNLOAD_EXTRACT_TIMESTAMP TRUE
        SYSTEM
    )
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
    set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
    FetchContent_MakeAvailable(raylib)
endif()

find_package(Threads REQUIRED)

# ---------------------------------------------------------------------------
# Game
# ---------------------------------------------------------------------------
set(SOURCES
    src/main.cpp
    src/automaton.cpp
    src/camera_controller.cpp
    src/cell_lights.cpp
    src/cell_painter.cpp
    src/cell_renderer.cpp
    src/intro.cpp
    src/lab.cpp
    src/post_process.cpp
    src/rules.cpp
    src/settings.cpp
    src/raygui_impl.c
    src/thread_pool.cpp
    src/ui.cpp
    src/world.cpp
)

set(HEADERS
    src/automaton.hpp
    src/camera_controller.hpp
    src/cell_lights.hpp
    src/cell_painter.hpp
    src/cell_renderer.hpp
    src/intro.hpp
    src/lab.hpp
    src/post_process.hpp
    src/rules.hpp
    src/settings.hpp
    src/thread_pool.hpp
    src/ui.hpp
    src/world.hpp
    ext/raygui-4.0/src/raygui.h
)

add_executable(${PROJECT_NAME} ${SOURCES} ${HEADERS})
target_link_libraries(${PROJECT_NAME} PRIVATE raylib Threads::Threads)

if(MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W3 /utf-8)
else()
    target_compile_options(${PROJECT_NAME} PRIVATE -Wall -Wextra)
endif()
# The simulation is the hot path: optimize it even in Debug builds (VS Code
# configures Debug by default), otherwise large grids get several times slower.
# MSVC is left alone because /O2 conflicts with its Debug runtime checks.
if(NOT MSVC)
    set_source_files_properties(src/automaton.cpp PROPERTIES COMPILE_OPTIONS
        "$<$<CONFIG:Debug>:-O2>")
endif()

# Third party code: no warnings
set_source_files_properties(src/raygui_impl.c PROPERTIES COMPILE_OPTIONS
    "$<IF:$<C_COMPILER_ID:MSVC>,/W0,-w>")

# Copy runtime data (music, shaders) next to the executable
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/audio $<TARGET_FILE_DIR:${PROJECT_NAME}>/audio
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        ${CMAKE_SOURCE_DIR}/shaders $<TARGET_FILE_DIR:${PROJECT_NAME}>/shaders
)
