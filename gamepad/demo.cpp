/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

/**
 * Drive the differential robot between the boxes, and use the other buttons from the program. Cappy tells how it goes.
 */

#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>
#include <mujoco_stage/SceneBuilder.h>
#include <mujoco_stage/Simulator.h>
#include <mujoco_stage/robots/GenericDifferentialRobot.h>
#include <mujoco_stage_plugins/Gamepad.h>

using DQ_robotics::DQ;
using DQ_robotics::E_;
using DQ_robotics::i_;
using DQ_robotics::j_;
using DQ_robotics::k_;
using mujoco_stage::SceneBuilder;
using mujoco_stage::Simulator;
using mujoco_stage_plugins::Gamepad;

int main()
{
    const int boxes = 6;
    SceneBuilder scene;
    scene.add_floor();
    scene.add_robot(mujoco_stage::robots::GenericDifferentialRobot::description(), "car_");
    for (int n = 0; n < boxes; n++)
    {
        const double x = 1.2 * (n + 1), y = n % 2 == 0 ? 0.18 : -0.18;
        scene.add_box("box_" + std::to_string(n), 1 + 0.5*E_*(x*i_ + y*j_ + 0.15*k_), {0.12, 0.18, 0.15},
                      SceneBuilder::BODY::FREE, {0.9, 0.4, 0.1, 1.0}, 1.0);
    }

    Simulator sim(Simulator::DISPLAY::WINDOW, "Gamepad");
    sim.load_model(scene.build());
    sim.reset_simulation("home");
    sim.set_camera_tracking("car_base");
    sim.set_panel_visible(Simulator::PANEL::ASSISTANT, true);

    const auto gamepad = std::make_shared<Gamepad>();
    sim.add_plugin("gamepad", gamepad);
    double speed = 12;
    sim.set_plugin_setting("gamepad", "right_wheel", "car_right_wheel");
    sim.set_plugin_setting("gamepad", "left_wheel", "car_left_wheel");
    sim.set_plugin_setting("gamepad", "speed", speed);
    sim.set_plugin_setting("gamepad", "mode", "drive");  // the left stick, and SOUTH to brake

    std::cout << "Left stick: drive. South (A, or the cross): brake. North (Y, or the triangle): start again.\n"
                 "Start: pause. Shoulders (LB and RB, or L1 and R1): slower and faster. Right trigger: vibrate." << std::endl;
    std::vector<DQ> places;
    for (int n = 0; n < boxes; n++)
        places.push_back(sim.get_base_pose("box_" + std::to_string(n)).translation());
    std::optional<bool> connected;
    bool finished = false;
    sim.start_simulation();
    while (!sim.should_close_window())
    {
        if (sim.get_simulation_time() > 0.5 && connected != gamepad->is_connected())
        {
            connected = gamepad->is_connected();
            sim.show_assistant_message(*connected ? "Drive between the boxes with the left stick, without touching them!"
                                                  : "Connect a gamepad to drive the robot.",
                                       Simulator::MESSAGE::INFO, Simulator::CAPPY::TIPS);
        }
        const double x = sim.get_body_pose("car_base").translation().vec3().x();
        if (x < 1)
            finished = false;
        else if (!finished && x > 1.2*boxes + 0.6)  // after the last box
        {
            finished = true;
            int moved = 0;
            for (int n = 0; n < boxes; n++)
                moved += (sim.get_base_pose("box_" + std::to_string(n)).translation() - places[static_cast<std::size_t>(n)]).vec4().norm() > 0.02;
            if (moved == 0)
                sim.show_assistant_message("Perfect! You did not touch any box.", Simulator::MESSAGE::INFO, Simulator::CAPPY::CELEBRATING);
            else
                sim.show_assistant_message("You arrived, and moved " + std::to_string(moved) + (moved == 1 ? " box" : " boxes")
                                           + ". Press NORTH to try again.", Simulator::MESSAGE::INFO, Simulator::CAPPY::NOTES);
        }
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
