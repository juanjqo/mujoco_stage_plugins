/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

#pragma once

#include <memory>
#include <string>
#include <vector>
#include <mujoco_stage/Plugin.h>

namespace mujoco_stage_plugins
{

/**
 * @brief A gamepad: all its buttons, sticks and triggers for your program. It can also drive a robot with two wheels, or move
 *        joints, without code (see its settings in README.md).
 *
 * It opens the first gamepad that it finds, also if it is plugged in later. The names are the positions, since the letters
 * change with the brand: SOUTH is A on Xbox, the cross on PlayStation, and B on Nintendo.
 *
 * @code
 * auto gamepad = std::make_shared<mujoco_stage_plugins::Gamepad>();
 * sim.add_plugin("gamepad", gamepad);
 * while (!sim.should_close_window())
 * {
 *     if (gamepad->was_pressed(Gamepad::BUTTON::NORTH))
 *         sim.reset_simulation();
 *     const double speed = 2.0 * gamepad->get_axis(Gamepad::AXIS::LEFT_Y);
 * }
 * @endcode
 *
 * Simulator::should_close_window() reads the gamepad. If it is not called for 250 ms, the gamepad reads as if nobody touched it, so
 * that a robot does not keep moving. The methods can be called from any thread, e.g., in the before_step() of your plugin.
 */
class Gamepad : public mujoco_stage::Plugin
{
public:
    enum class BUTTON
    {
        SOUTH,  ///< the four of the right hand, by their position
        EAST,
        WEST,
        NORTH,
        BACK,  ///< Back, View, Share or Select
        GUIDE, ///< the logo. The system may keep it for itself
        START, ///< Start, Menu or Options
        LEFT_STICK,  ///< pressing the stick
        RIGHT_STICK,
        LEFT_SHOULDER,  ///< above the trigger: LB or L1
        RIGHT_SHOULDER,
        DPAD_UP,
        DPAD_DOWN,
        DPAD_LEFT,
        DPAD_RIGHT,
        MISC,  ///< an extra one, e.g., that of the microphone or the screenshots
        RIGHT_PADDLE_1,  ///< those of the back. Few gamepads have them
        LEFT_PADDLE_1,
        RIGHT_PADDLE_2,
        LEFT_PADDLE_2,
        TOUCHPAD
    };

    enum class AXIS
    {
        LEFT_X,  ///< the sticks: from -1 (left, or down) to 1 (right, or up)
        LEFT_Y,
        RIGHT_X,
        RIGHT_Y,
        LEFT_TRIGGER,  ///< the triggers: from 0 to 1 (pressed)
        RIGHT_TRIGGER
    };

    Gamepad();
    ~Gamepad() override;

    bool is_connected() const;
    std::string get_name() const;  ///< of the gamepad, or an empty text if there is none

    bool is_pressed(const BUTTON& button) const;
    /// Whether it was pressed since the last time that this was called for that button: once for each press, even if it is held
    bool was_pressed(const BUTTON& button);
    std::vector<BUTTON> get_pressed_buttons() const;

    /// Without the movements smaller than the setting dead_zone
    double get_axis(const AXIS& axis) const;

    /// Makes it vibrate, from 0 to 1, if it can. The next call of should_close_window() starts it
    void rumble(const double& strength, const double& seconds = 0.1);

    /// Its name as a text, e.g., "south" or "dpad_up"
    static std::string to_string(const BUTTON& button);

    // For the simulator
    void start(mujoco_stage::Simulator& sim) override;
    void stop(mujoco_stage::Simulator& sim) override;
    void before_model_change(mujoco_stage::Simulator& sim) override;
    void model_changed(mujoco_stage::Simulator& sim) override;
    void setting_changed(mujoco_stage::Simulator& sim, const std::string& name) override;
    void update(mujoco_stage::Simulator& sim) override;
    void button_pressed(mujoco_stage::Simulator& sim, const std::string& name) override;
    bool has_before_step() const override;
    void before_step(mujoco_stage::Simulator& sim) override;

private:
    class Impl;
    std::unique_ptr<Impl> impl_;
};

}  // namespace mujoco_stage_plugins
