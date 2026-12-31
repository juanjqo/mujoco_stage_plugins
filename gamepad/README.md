# Gamepad

Use a gamepad in your program: all its buttons, sticks and triggers, and its vibration. It can also drive a robot with two wheels, or
move the joints of any robot, without code.

It opens the first gamepad that it finds, also if you plug it in later. Xbox, PlayStation, Nintendo, 8BitDo and many others work. For an
8BitDo Ultimate 2C Wireless, use its 2.4 GHz receiver or a USB cable.

If it does not find any, a message tells it after two seconds. On macOS, the usual reason is that libusb was not installed when the plugin was
built: macOS does not have a driver for the gamepads that connect as those of the Xbox 360, and libusb reads them.

## Try it

On macOS, first install libusb with [Homebrew](https://brew.sh). Linux does not need it:

```bash
brew install libusb
```

From the root of this repository, with mujoco_stage installed:

```bash
./build.sh
./build/gamepad/gamepad_demo
```

| Control | What it does in the demo |
|---|---|
| Left stick | Drives between the boxes. You feel the hits |
| `SOUTH` | Brakes |
| `NORTH` | Starts again |
| `START` | Pauses and continues |
| `LEFT_SHOULDER`, `RIGHT_SHOULDER` | Slower and faster |
| Right trigger | Vibrates |

Cappy, the capybara of mujoco_stage, tells how many boxes you moved.

## Capy Kart

![A capybara with an orange on its head drifts in a red kart, which leaves smoke and black marks on the road. A panel shows the map and the times](kart/capy_kart.jpg)

```bash
./build/gamepad/capy_kart
```

A capybara races in its kart, and you drive it. Without a gamepad, it drives alone, and laps in about 28 s. Can you beat it?

| Control | What it does |
|---|---|
| Right trigger, or `SOUTH` | Accelerates |
| Left trigger, or `EAST` | Brakes, and then goes backwards |
| Left stick, or `DPAD_LEFT` and `DPAD_RIGHT` | Turns |
| `NORTH` | Changes the camera: behind the kart, or what the capybara sees |
| `RIGHT_SHOULDER`, held in a curve | Drifts, which fills the turbo. The stick closes or opens the curve |
| `LEFT_SHOULDER`, held | Turbo, while it has some |
| `WEST` | The capybara drives, or you again |
| `DPAD_DOWN` | Back to the road |
| `BACK` | Starts again |
| `START` | Pauses and continues |

The **Plugins** panel has the map, the times and the volume, and Cappy comments the race. The gamepad vibrates with the hits, the curbs and the grass.

The kart moves with the physics of MuJoCo: the engine turns its rear wheels, and the friction does the rest. Three things make it easier to drive: at
high speed it turns less, its wheels do not lock, and a small torque helps it to turn as the wheels say. In a drift, the rear wheels spin and lose
their grip, and the program holds the angle of the kart.

- [capy_kart.cpp](kart/capy_kart.cpp): the race is a plugin that uses the gamepad, and drives the kart before each step of the physics.
- [Speaker.h](kart/Speaker.h): the sounds. There are no recordings: it computes the V8 engine, the tires, the turbo and the hits as they play, with
  [miniaudio](https://miniaud.io).
- [models/kart.xml](kart/models/kart.xml): the kart and its capybara. The editor can open it, and also the circuit, `models/capy_kart.xml`.
- [make_models.py](kart/make_models.py): makes the shapes, the images and the circuit. To race on another one, change `POINTS`, and run it.

## In your program

```cpp
#include <mujoco_stage_plugins/Gamepad.h>

using mujoco_stage_plugins::Gamepad;

const auto gamepad = std::make_shared<Gamepad>();
sim.add_plugin("gamepad", gamepad);  // after load_model()
while (!sim.should_close_window())
{
    if (gamepad->was_pressed(Gamepad::BUTTON::NORTH))
        sim.reset_simulation();
    if (gamepad->is_pressed(Gamepad::BUTTON::RIGHT_SHOULDER))
        close_the_gripper();
    const double forward = gamepad->get_axis(Gamepad::AXIS::LEFT_Y);
    // ...
}
```

| Method | What it gives |
|---|---|
| `is_pressed(button)` | Whether it is pressed now |
| `was_pressed(button)` | Whether it was pressed since the last time that you asked: once for each press, even if it is held |
| `get_pressed_buttons()` | All those that are pressed. `Gamepad::to_string(button)` gives their names |
| `get_axis(axis)` | A stick, from -1 to 1 (up and right are positive), or a trigger, from 0 to 1 |
| `rumble(strength, seconds)` | Makes it vibrate, from 0 to 1 |
| `is_connected()`, `get_name()` | Whether there is a gamepad, and which one |

The names of the buttons are their positions, since the letters change with the brand:

| `BUTTON` | Xbox | PlayStation | Nintendo |
|---|---|---|---|
| `SOUTH`, `EAST`, `WEST`, `NORTH` | A, B, X, Y | Cross, circle, square, triangle | B, A, Y, X |
| `LEFT_SHOULDER`, `RIGHT_SHOULDER` | LB, RB | L1, R1 | L, R |
| `BACK`, `START` | View, Menu | Share, Options | -, + |
| `LEFT_STICK`, `RIGHT_STICK` | Pressing the sticks | L3, R3 | Pressing the sticks |
| `DPAD_UP`, `DPAD_DOWN`, `DPAD_LEFT`, `DPAD_RIGHT` | The directional pad | The same | The same |
| `GUIDE`, `MISC`, `TOUCHPAD`, `RIGHT_PADDLE_1`... | The logo, and those that only some gamepads have | | |

`AXIS` has `LEFT_X`, `LEFT_Y`, `RIGHT_X`, `RIGHT_Y`, `LEFT_TRIGGER` and `RIGHT_TRIGGER`.

- **Any thread can call these methods**, also the `before_step()` of your own plugin, for a controller.
- **`should_close_window()` reads the gamepad**, also in headless mode. If your program does not call it for 250 ms, or the gamepad is
  disconnected, everything reads as if nobody touched it, so the robot does not keep moving.

In your CMake, add this folder and link the gamepad. It needs nothing else:

```cmake
add_subdirectory(mujoco_stage_plugins/gamepad)
target_link_libraries(my_program PRIVATE mujoco_stage_gamepad)
```

## Without code

In the editor, load a scene, choose **Plugins > Load plugin...** and open `build/gamepad/libgamepad.so`. The **Plugins** panel
draws the gamepad, with what you press in color. Choose there the `mode`:

- **`read`**, at first: it does not move anything.
- **`drive`**: the left stick drives two wheels. Write the names of their joints in `right_wheel` and `left_wheel`. A positive velocity must
  roll both forward.
- **`joints`**: each control moves the joint that you write in it, or none if it is empty: `left_y`, `left_x`, `right_y`, `right_x`, `triggers`,
  `shoulders`, `dpad_y` and `dpad_x`. The last four are pairs: the right trigger moves the joint, and the left one moves it back.

The joints need an actuator of **velocity** or of **position**. With one of position, the stick moves its target, and the joint stays where you
leave it. If a joint is wrong, a message tells it and nothing moves.

| Setting | What it is |
|---|---|
| `speed` | That of the joints with the stick all the way, in rad/s (m/s if the joint slides). Start low with an arm |
| `brake` | The button that stops the joints while it is pressed, or `none` |
| `dead_zone` | The small movements of the sticks and the triggers that are ignored |
| `rumble`, `min_force` | Vibrate when two objects of the scene hit each other with more than that force (N), in the modes `drive` and `joints` |

While the controls are centered, the plugin does not command the joints, so your controller can do it.

Your program can use these modes too, also without linking the gamepad:

```cpp
sim.load_plugin("gamepad", "build/gamepad/libgamepad.so");
sim.set_plugin_setting("gamepad", "right_wheel", "car_right_wheel");
sim.set_plugin_setting("gamepad", "left_wheel", "car_left_wheel");
sim.set_plugin_setting("gamepad", "mode", "drive");
```

## Build only this plugin

```bash
cmake -S gamepad -B build-gamepad
cmake --build build-gamepad
```

Inside, it uses [SDL3](https://libsdl.org), which you do not need to know nor install: the first time, CMake downloads it (16 MB) and builds it
into the plugin. On macOS, with [libusb](https://libusb.info).
