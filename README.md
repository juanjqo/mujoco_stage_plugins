# mujoco_stage_plugins

[Plugins](https://github.com/juanjqo/mujoco_stage/blob/main/docs/plugins.md) for [mujoco_stage](https://github.com/juanjqo/mujoco_stage).
Each one adds something that mujoco_stage does not have, often with another library, and is a single file that you load in the editor or in
your program.

| Plugin | What it adds | Library |
|---|---|---|
| [gamepad](gamepad) | All the buttons, sticks and triggers of a gamepad for your program. It also drives a robot with two wheels or moves joints without code, and vibrates with the hits. With [Capy Kart](gamepad#capy-kart), a race of a capybara in its kart | [SDL](https://libsdl.org), and [miniaudio](https://miniaud.io) for the race |
| [piano](piano) | A piano that sounds when something pushes its keys, and that also plays songs on its own, with their notes falling on the keys | [miniaudio](https://miniaud.io) |
| [sound](sound) | The objects sound when they hit each other. Its README is a **tutorial to write a plugin** | [miniaudio](https://miniaud.io) |

## Build

Install [mujoco_stage](https://github.com/juanjqo/mujoco_stage) 2.37.0 or later. On macOS, also install libusb with
[Homebrew](https://brew.sh), which the [gamepad](gamepad) needs:

```bash
brew install libusb
```

Then:

```bash
git clone https://github.com/juanjqo/mujoco_stage_plugins.git
cd mujoco_stage_plugins
./build.sh
```

It works on Linux and macOS, and it is the same as `cmake -B build` and `cmake --build build`. CMake downloads the libraries that the
plugins need.

**Build them again when you update mujoco_stage**, unless only the last number of its version changes (since 2.32.2): a plugin built with
2.32.2 is loaded by 2.32.5, but not by 2.33.0.

## Use

**In the editor**: **Plugins > Load plugin...**, and choose the file, e.g., `build/sound/libsound.so`. The editor remembers it, and a click in
that menu loads it the next time.

**In your program**, after `load_model()`:

```cpp
sim.load_plugin("sound", "build/sound/libsound.so");
```

A plugin runs its code with all the permissions of your program: load only those that you trust.

## Write your own

Copy the folder `sound`, which can also be built on its own, and follow [its tutorial](sound/README.md). A plugin with large dependencies, e.g.,
those of a robot driver, is better in its own repository.

## License

LGPL-3.0-or-later, as mujoco_stage. miniaudio is in the public domain, or MIT-0. SDL uses the zlib license, and libusb, LGPL-2.1-or-later.
