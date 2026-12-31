/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

/**
 * Drive the differential robot between the boxes, and use the other buttons from the program.
 */

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
#include <mujoco_stage/SceneBuilder.h>
#include <mujoco_stage/Simulator.h>
#include <mujoco_stage/robots/GenericDifferentialRobot.h>
#include <mujoco_stage_plugins/Gamepad.h>

using DQ_robotics::E_;
using DQ_robotics::i_;
using DQ_robotics::j_;
using DQ_robotics::k_;
using mujoco_stage::SceneBuilder;
using mujoco_stage::Simulator;
using mujoco_stage_plugins::Gamepad;

int main()
{
    SceneBuilder scene;
    scene.add_floor();
    scene.add_robot(mujoco_stage::robots::GenericDifferentialRobot::description(), "car_");
    for (int n = 0; n < 6; n++)
    {
        const double x = 1.2 * (n + 1), y = n % 2 == 0 ? 0.18 : -0.18;
        scene.add_box("box_" + std::to_string(n), 1 + 0.5*E_*(x*i_ + y*j_ + 0.15*k_), {0.12, 0.18, 0.15},
                      SceneBuilder::BODY::FREE, {0.9, 0.4, 0.1, 1.0}, 1.0);
    }

    Simulator sim(Simulator::DISPLAY::WINDOW, "Gamepad");
    sim.load_model(scene.build());
    sim.reset_simulation("home");
    sim.set_camera_tracking("car_base");

    const auto gamepad = std::make_shared<Gamepad>();
    sim.add_plugin("gamepad", gamepad);
    double speed = 12;
    sim.set_plugin_setting("gamepad", "right_wheel", "car_right_wheel");
    sim.set_plugin_setting("gamepad", "left_wheel", "car_left_wheel");
    sim.set_plugin_setting("gamepad", "speed", speed);
    sim.set_plugin_setting("gamepad", "mode", "drive");  // the left stick, and SOUTH to brake

    std::cout << "Left stick: drive. South (A, or the cross): brake. North (Y, or the triangle): start again.\n"
                 "Start: pause. Shoulders (LB and RB, or L1 and R1): slower and faster. Right trigger: vibrate." << std::endl;
    sim.start_simulation();
    while (!sim.should_close_window())
    {
        if (gamepad->was_pressed(Gamepad::BUTTON::NORTH))
            sim.reset_simulation("home");
        if (gamepad->was_pressed(Gamepad::BUTTON::START))
            sim.is_simulation_running() ? sim.stop_simulation() : sim.start_simulation();
        const double change = 2.0*gamepad->was_pressed(Gamepad::BUTTON::RIGHT_SHOULDER)
                              - 2.0*gamepad->was_pressed(Gamepad::BUTTON::LEFT_SHOULDER);
        if (change != 0)
        {
            speed = std::min(20.0, std::max(2.0, speed + change));
            sim.set_plugin_setting("gamepad", "speed", speed);
            std::cout << "Speed: " << speed << " rad/s" << std::endl;
        }
        if (gamepad->get_axis(Gamepad::AXIS::RIGHT_TRIGGER) > 0)
            gamepad->rumble(gamepad->get_axis(Gamepad::AXIS::RIGHT_TRIGGER));
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}
