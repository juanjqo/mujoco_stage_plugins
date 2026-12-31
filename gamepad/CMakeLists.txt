cmake_minimum_required(VERSION 3.18)
project(mujoco_stage_gamepad LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(mujoco_stage 2.36.0 REQUIRED)

# Use the SDL of the computer if there is one. Otherwise build SDL3 into the plugin
find_package(SDL3 3.2 QUIET CONFIG)
if(NOT TARGET SDL3::SDL3)
    find_package(SDL2 2.0.14 QUIET CONFIG)
endif()
if(NOT TARGET SDL3::SDL3 AND NOT TARGET SDL2::SDL2)
    include(FetchContent)
    set(SDL_SHARED OFF)
    set(SDL_STATIC ON)
    set(SDL_TEST_LIBRARY OFF)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    FetchContent_Declare(sdl3
        URL https://github.com/libsdl-org/SDL/releases/download/release-3.2.20/SDL3-3.2.20.tar.gz
        URL_HASH SHA256=467600ae090dd28616fa37369faf4e3143198ff1da37729b552137e47f751a67)
    FetchContent_MakeAvailable(sdl3)
endif()

# The gamepad for your program: link this and include <mujoco_stage_plugins/Gamepad.h>. SDL stays inside
add_library(mujoco_stage_gamepad STATIC gamepad.cpp)
target_include_directories(mujoco_stage_gamepad PUBLIC include)
target_link_libraries(mujoco_stage_gamepad PUBLIC mujoco_stage::mujoco_stage)
if(TARGET SDL3::SDL3)
    target_link_libraries(mujoco_stage_gamepad PRIVATE SDL3::SDL3)
    target_compile_definitions(mujoco_stage_gamepad PRIVATE GAMEPAD_SDL3)
else()
    target_link_libraries(mujoco_stage_gamepad PRIVATE SDL2::SDL2)
endif()

# The same one, as a file that the editor can load
add_library(gamepad MODULE plugin.cpp)
target_link_libraries(gamepad PRIVATE mujoco_stage_gamepad)
if(TARGET SDL3-static AND UNIX AND NOT APPLE)
    # Hide the SDL inside the plugin, which would be mixed with that of a program that has another version
    target_link_options(gamepad PRIVATE "LINKER:--exclude-libs,libSDL3.a")
endif()
set_target_properties(mujoco_stage_gamepad gamepad PROPERTIES
    POSITION_INDEPENDENT_CODE ON CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
if(WIN32)
    target_compile_definitions(mujoco_stage_gamepad PRIVATE NOMINMAX)
endif()

# Drive through a slalom
add_executable(gamepad_demo demo.cpp)
target_link_libraries(gamepad_demo PRIVATE mujoco_stage_gamepad mujoco_stage::generic_robots)
