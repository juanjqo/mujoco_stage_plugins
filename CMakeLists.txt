# Builds the plugins of this repository. Each folder can also be built on its own
cmake_minimum_required(VERSION 3.18)
project(mujoco_stage_plugins LANGUAGES C CXX)

add_subdirectory(gamepad)
add_subdirectory(piano)
add_subdirectory(sound)
