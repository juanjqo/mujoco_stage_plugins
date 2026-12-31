# Tutorial: a plugin that uses another library

mujoco_stage is silent. This plugin makes the objects sound when they hit each other, with [miniaudio](https://miniaud.io), a library that
mujoco_stage does not have, nor needs to know about. Everything ends in one file, `libsound.so`.

The same steps are for any other library: that of a robot, a network, a camera, etc.

1. [Try it](#1-try-it)
2. [An empty plugin](#2-an-empty-plugin)
3. [Add the library](#3-add-the-library)
4. [Use the library, without the simulator](#4-use-the-library-without-the-simulator)
5. [Connect it with the simulator](#5-connect-it-with-the-simulator)
6. [Find the hits](#6-find-the-hits)
7. [Add settings](#7-add-settings)
8. [What is in the file](#8-what-is-in-the-file)

The complete code is in [sound.cpp](sound.cpp) and [CMakeLists.txt](CMakeLists.txt).

## 1. Try it

[Build the plugins](../README.md#build), and run the demo:

```bash
./build/sound/sound_demo
```

Boxes and balls fall, and each one sounds. Press the button to reset the simulation to hear them again, and change the material in the **Plugins**
panel. Or use the editor: **Plugins > Load plugin...**, choose `build/sound/libsound.so`, add some objects above the floor, and start the
simulation.

[demo.cpp](demo.cpp) does not include miniaudio nor link it. It only has this line:

```cpp
sim.load_plugin("sound", SOUND_PLUGIN);  // the path of libsound.so
```

## 2. An empty plugin

A plugin is a class that derives from `Plugin`, and a macro that lets mujoco_stage find it in the file:

```cpp
#include <iostream>
#include <mujoco_stage/Plugin.h>
#include <mujoco_stage/Simulator.h>

using mujoco_stage::Simulator;

class Sound : public mujoco_stage::Plugin
{
public:
    void start(Simulator&) override { std::cout << "Hello" << std::endl; }
    void stop(Simulator&) override { std::cout << "Bye" << std::endl; }
};

MUJOCO_STAGE_PLUGIN(Sound)
```

mujoco_stage calls its methods: `start()` when the plugin is loaded, and `stop()` when it is removed or the program ends.
[There are more](https://github.com/juanjqo/mujoco_stage/blob/main/docs/plugins.md), and all of them are optional.

It is built as a `MODULE`, a library that is loaded while a program runs:

```cmake
cmake_minimum_required(VERSION 3.18)
project(mujoco_stage_sound LANGUAGES C CXX)

find_package(mujoco_stage 2.14 REQUIRED)
add_library(sound MODULE sound.cpp)
target_link_libraries(sound PRIVATE mujoco_stage::mujoco_stage)
```

It already works: load it in the editor from a terminal, and it says hello.

## 3. Add the library

miniaudio is one file of C, so the plugin can compile it with its own code. CMake downloads it:

```cmake
include(FetchContent)
FetchContent_Declare(miniaudio
    URL https://github.com/mackron/miniaudio/archive/refs/tags/0.11.26.tar.gz
    URL_HASH SHA256=838ba55a21c9142adf7b76bdc4351e5cd8b7ae128f46b25ec25f94ae9969c600
    SOURCE_SUBDIR none)  # only download it
FetchContent_MakeAvailable(miniaudio)

add_library(sound MODULE sound.cpp ${miniaudio_SOURCE_DIR}/miniaudio.c)
target_include_directories(sound SYSTEM PRIVATE ${miniaudio_SOURCE_DIR})
```

Then hide what it defines:

```cmake
set_target_properties(sound PROPERTIES C_VISIBILITY_PRESET hidden CXX_VISIBILITY_PRESET hidden VISIBILITY_INLINES_HIDDEN ON)
```

So miniaudio is a private matter of this plugin. Another one can use another version of it, and they do not mix.

## 4. Use the library, without the simulator

The class `Speaker` opens the speaker and plays notes. It does not know that there is a simulator, so you can write it, try it and use it anywhere
else. This is what its user sees:

```cpp
class Speaker
{
public:
    Speaker();   // opens the speaker, or throws an exception
    ~Speaker();  // closes it
    void hit(const Material& material, const double& pitch, const double& loudness);
};
```

miniaudio asks for the sound from its own thread, some hundreds of times per second, while `hit()` is called from another one. A mutex protects the
notes, which is all that they share:

```cpp
void hit(const Material& material, const double& pitch, const double& loudness)
{
    const std::lock_guard<std::mutex> lock(mutex_);
    notes_[next_] = {material.frequency * pitch, material.duration, loudness, 0};
    next_ = (next_ + 1) % notes_.size();  // the oldest one is replaced
}
```

There are no sound files: each note is computed. See `play()` in [sound.cpp](sound.cpp).

**The thread of the library does not use the simulator.** That keeps the plugin simple. If yours must do it, pause it while the scene changes: see
[Plugins with threads](https://github.com/juanjqo/mujoco_stage/blob/main/docs/plugins.md#plugins-with-threads).

## 5. Connect it with the simulator

Open what you need in `start()`, and close it in `stop()`:

```cpp
void start(Simulator&) override { speaker_ = std::make_unique<Speaker>(); }
void stop(Simulator&) override { speaker_.reset(); }
```

Do not open it in the constructor. If `start()` throws an exception, e.g., because there is no speaker, the plugin is not loaded, and the editor
shows the message.

`stop()` must leave nothing running. Here, the destructor of `Speaker` waits for the thread of miniaudio.

## 6. Find the hits

Two methods could look at the contacts:

- `update()` is called each time that the window is drawn. A short hit can start and end between two calls, and nobody would hear it.
- `before_step()` is called before each step of the simulation, so it sees all of them. It is only called if `has_before_step()` returns `true`.

```cpp
bool has_before_step() const override { return true; }

void before_step(Simulator& sim) override
{
    // The force between each two bodies: they can touch at many points
    std::map<Pair, double> forces;
    for (const Simulator::Contact& contact : sim.get_contacts("world"))
        forces[std::minmax(contact.body, contact.other_body)] += contact.force.vec3().norm();
    // ...
```

A contact is not a hit: a box at rest touches the floor all the time. It is a hit if the two bodies were apart just before:

```cpp
    for (const auto& [pair, force] : forces)
    {
        const auto touch = touches_.find(pair);
        const bool is_new = touch == touches_.end() || time - touch->second > SEPARATION;
        touches_[pair] = time;
        if (is_new && time > quiet_until_ && force > min_force)
            speaker_->hit(/* ... */);
    }
}
```

`SEPARATION` is 0.03 s, because an object at rest can tremble, and it would sound like a drum.

Two details that are easy to forget:

- **The simulation waits for `before_step()`.** Keep it much shorter than the timestep: no files, no network, and no waiting for a device. Here, it only
  writes a note, and the thread of miniaudio plays it.
- **The scene can change.** `model_changed()` is called when it is edited or another one is loaded, and the time goes back when the simulation is reset.
  What the plugin remembers is then old, so it starts again:

  ```cpp
  void model_changed(Simulator&) override { last_time_ = -1; }
  ```

`before_step()` is not called when a recording is replayed, so a replay is silent.

## 7. Add settings

Add them in the constructor:

```cpp
Sound()
{
    add_number_setting("volume", 0.5, 0, 1);
    add_number_setting("min_force", 5.0, 0, 100, "Weaker hits are silent (N)");
    add_choice_setting("material", "wood", {"wood", "plastic", "metal"});
}
```

That is all for the window: they appear in the **Plugins** panel, Ctrl+Z undoes their changes, and they are saved with the scene. Read them where they
are used, from any thread:

```cpp
const double min_force = get_setting("min_force").as_double();
```

## 8. What is in the file

`libsound.so` has the plugin and miniaudio. You can give that file to somebody who has never heard of miniaudio, if they have:

- the same operating system, and
- the same version of mujoco_stage (since 2.32.2, only the last number can be different). Otherwise, it is not loaded, and the message says both versions.

It is so because miniaudio was **compiled with the plugin**. It depends on how you add your library:

| Your library | Where it ends | What the user needs |
|---|---|---|
| Source files, or only headers | In the file | Nothing |
| Static (`.a`), built with `-fPIC` | In the file | Nothing |
| Shared (`.so`, `.dylib`, `.dll`) | Outside | To install it too |

The last one is usual for large libraries, such as OpenCV, and for the drivers of robots. The CMake code is the usual one:

```cmake
find_package(OpenCV REQUIRED)
target_link_libraries(my_plugin PRIVATE ${OpenCV_LIBS})
```

If the library is missing when the plugin is loaded, the message has its name. On Linux, this command lists what a plugin needs:

```bash
ldd build/sound/libsound.so
```

Before you share a file with another library inside, read the license of that library.

## If something fails

| What happens | Why |
|---|---|
| It was built with another version of mujoco_stage | Build it again |
| It was built again after it was loaded | Start the program again: a library stays loaded until the program ends |
| This computer has no speaker | It is usual in a server, a container or a remote session |
| It crashes when it reads the joints | It was built with options such as `-march=native`, which change how Eigen handles the memory. Use those of mujoco_stage |
| Nothing sounds | The simulation is paused, the volume is 0, or the hits are weaker than `min_force` |
