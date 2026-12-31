cmake_minimum_required(VERSION 3.18)
project(mujoco_stage_gamepad LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(mujoco_stage 2.37.0 REQUIRED)

# SDL3 is built into the plugin, also if the computer has it: it is the same version everywhere. On macOS, that of Homebrew is built without
# libusb, which reads the wired gamepads of the Xbox 360 kind, since the system does not have a driver for them
if(NOT TARGET SDL3::SDL3)
    include(FetchContent)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    set(SDL_SHARED OFF)
    set(SDL_STATIC ON)
    set(SDL_TEST_LIBRARY OFF)
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    foreach(part VIDEO AUDIO CAMERA RENDER GPU)
        set(SDL_${part} OFF)  # only the gamepads are used
    endforeach()
    set(SDL_UNIX_CONSOLE_BUILD ON)  # without video, it does not need X11 nor Wayland
    if(APPLE)
        set(SDL_HIDAPI_LIBUSB_SHARED OFF)  # link libusb, since it would not be found in the folder of Homebrew
    endif()
    FetchContent_Declare(sdl3
        URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
        URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427)
    FetchContent_MakeAvailable(sdl3)
    if(APPLE AND NOT LibUSB_LIBRARY)
        message(WARNING "libusb is not installed, so the gamepad plugin will not find many wired gamepads, e.g., those of Xbox and 8BitDo. "
                        "Install it and build again: brew install libusb")
    endif()
endif()

# The gamepad for your program: link this and include <mujoco_stage_plugins/Gamepad.h>. SDL stays inside
add_library(mujoco_stage_gamepad STATIC gamepad.cpp)
target_include_directories(mujoco_stage_gamepad PUBLIC include)
target_link_libraries(mujoco_stage_gamepad PUBLIC mujoco_stage::mujoco_stage)
target_link_libraries(mujoco_stage_gamepad PRIVATE SDL3::SDL3)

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

# Race with a capybara. Its sounds use miniaudio, as those of the plugins sound and piano
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
FetchContent_Declare(miniaudio
    URL https://github.com/mackron/miniaudio/archive/refs/tags/0.11.26.tar.gz
    URL_HASH SHA256=838ba55a21c9142adf7b76bdc4351e5cd8b7ae128f46b25ec25f94ae9969c600
    SOURCE_SUBDIR none)
FetchContent_MakeAvailable(miniaudio)
add_executable(capy_kart kart/capy_kart.cpp ${miniaudio_SOURCE_DIR}/miniaudio.c)
target_include_directories(capy_kart SYSTEM PRIVATE ${miniaudio_SOURCE_DIR})
target_link_libraries(capy_kart PRIVATE mujoco_stage_gamepad)
if(WIN32)
    target_compile_definitions(capy_kart PRIVATE NOMINMAX)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(capy_kart PRIVATE Threads::Threads ${CMAKE_DL_LIBS} m)
endif()
target_compile_definitions(capy_kart PRIVATE _USE_MATH_DEFINES CAPY_KART_MODELS="${CMAKE_CURRENT_SOURCE_DIR}/kart/models")
