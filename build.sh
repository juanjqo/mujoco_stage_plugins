#!/bin/sh
# Configure and build all the plugins and their demos, in the folder build:
#
#   ./build.sh
#   ./build.sh --help
#
# mujoco_stage has to be installed. Run it again each time that you update mujoco_stage.
#
# The options are for CMake, which keeps them for the next time. For example, if mujoco_stage is in a folder of your own:
#
#   ./build.sh -DCMAKE_PREFIX_PATH="$HOME/opt"
#
# It works on Linux and macOS.
set -eu

for option do
    case $option in
        -h | --help) sed -n '2,/^set/s/^# \{0,1\}//p' "$0"; exit 0 ;;
    esac
done

cd "$(dirname "$0")"

# The number of processors: nproc is not on macOS
jobs=$(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN 2>/dev/null || echo 4)

cmake -S . -B build "$@"  # Release, unless another CMAKE_BUILD_TYPE is given
cmake --build build --parallel "$jobs"

echo
echo "The plugins, to load them in the editor or in your program:"
for plugin in build/*/lib*.so; do  # .so on macOS too
    echo "  $PWD/$plugin"
done
