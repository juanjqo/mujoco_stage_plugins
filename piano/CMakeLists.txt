cmake_minimum_required(VERSION 3.18)
project(mujoco_stage_piano LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(mujoco_stage 2.30.0 REQUIRED)

# The library that mujoco_stage does not have. SOURCE_SUBDIR has no CMakeLists.txt, so it is only downloaded
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
include(FetchContent)
FetchContent_Declare(miniaudio
    URL https://github.com/mackron/miniaudio/archive/refs/tags/0.11.26.tar.gz
    URL_HASH SHA256=838ba55a21c9142adf7b76bdc4351e5cd8b7ae128f46b25ec25f94ae9969c600
    SOURCE_SUBDIR none)
FetchContent_MakeAvailable(miniaudio)

# The plugin: its code and that of miniaudio, in one file
add_library(piano MODULE piano.cpp ${miniaudio_SOURCE_DIR}/miniaudio.c)
target_include_directories(piano SYSTEM PRIVATE ${miniaudio_SOURCE_DIR})
target_link_libraries(piano PRIVATE mujoco_stage::mujoco_stage)

# What miniaudio defines is not seen from outside, so another plugin can have its own version of it
set_target_properties(piano PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)

if(WIN32)
    target_compile_definitions(piano PRIVATE NOMINMAX)
else()
    find_package(Threads REQUIRED)
    target_link_libraries(piano PRIVATE Threads::Threads ${CMAKE_DL_LIBS} m)
endif()

# The piano plays a song
add_executable(piano_demo demo.cpp)
target_link_libraries(piano_demo PRIVATE mujoco_stage::mujoco_stage)
target_compile_definitions(piano_demo PRIVATE PIANO_PLUGIN="$<TARGET_FILE:piano>" PIANO_MODEL="${CMAKE_CURRENT_SOURCE_DIR}/piano.xml")
add_dependencies(piano_demo piano)
