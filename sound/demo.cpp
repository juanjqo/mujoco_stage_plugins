/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

/**
 * Boxes and balls that fall one after another, with the plugin of sound. This program does not use miniaudio: it only loads
 * the plugin.
 */

#include <chrono>
#include <iostream>
#include <string>
#include <thread>
#include <mujoco_stage/SceneBuilder.h>
#include <mujoco_stage/Simulator.h>

using DQ_robotics::DQ;
using DQ_robotics::E_;
using DQ_robotics::i_;
using DQ_robotics::j_;
using DQ_robotics::k_;
using mujoco_stage::SceneBuilder;
using mujoco_stage::Simulator;
using BODY = SceneBuilder::BODY;

int main()
{
    SceneBuilder scene;
    scene.add_floor();
    for (int n = 0; n < 5; n++)
    {
        const double x = 0.4 * n - 0.8, z = 0.5 + 0.6 * n;  // the last ones fall later, and faster
        scene.add_box("box_" + std::to_string(n), 1 + 0.5*E_*(x*i_ + 0.2*j_ + z*k_), {0.08, 0.08, 0.08}, BODY::FREE,
                      {0.8, 0.5, 0.2, 1.0}, 0.5);
        scene.add_sphere("ball_" + std::to_string(n), 1 + 0.5*E_*(x*i_ - 0.2*j_ + (z + 0.2)*k_), 0.06, BODY::FREE,
                         {0.2, 0.5, 0.8, 1.0}, 0.3);
    }

    Simulator sim(Simulator::DISPLAY::WINDOW, "Sound");
    sim.load_model(scene.build());
    try
    {
        sim.load_plugin("sound", SOUND_PLUGIN);
    }
    catch (const std::runtime_error& e)
    {
        std::cerr << e.what() << std::endl;
        return 1;
    }
    sim.set_panel_visible(Simulator::PANEL::ASSISTANT, true);
    sim.show_assistant_message("Listen! Each pair falls from higher than the previous one, so it hits faster, and sounds louder.",
                               Simulator::MESSAGE::INFO, Simulator::CAPPY::NEWTON);
    sim.start_simulation();
    double last_time = 0;
    while (!sim.should_close_window())
    {
        const double time = sim.get_simulation_time();
        if (last_time < 7 && time >= 7)  // also after a reset
            sim.show_assistant_message("Again? Press Backspace. Or click a box, and pull it with Ctrl + drag.",
                                       Simulator::MESSAGE::INFO, Simulator::CAPPY::TIPS);
        last_time = time;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}
