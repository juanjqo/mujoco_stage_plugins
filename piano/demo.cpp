/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

/**
 * A piano on a table, which plays a song on its own.
 */

#include <chrono>
#include <iostream>
#include <string>
#include <thread>
#include <mujoco_stage/SceneBuilder.h>
#include <mujoco_stage/Simulator.h>

using DQ_robotics::E_;
using DQ_robotics::k_;
using mujoco_stage::SceneBuilder;
using mujoco_stage::Simulator;

int main()
{
    SceneBuilder scene;
    scene.add_floor();
    scene.add_box("table", 1 + 0.5*E_*(0.35*k_), {0.75, 0.25, 0.35}, SceneBuilder::BODY::FIXED, {0.55, 0.38, 0.22, 1.0});
    scene.add_model_from_file(PIANO_MODEL, "piano_", 1 + 0.5*E_*(0.7*k_));

    Simulator sim(Simulator::DISPLAY::WINDOW, "Piano");
    sim.load_model(scene.build());
    sim.set_camera_view({0.72*k_, 1.95, 90, -40});
    using PANEL = Simulator::PANEL;
    for (const PANEL& panel : {PANEL::SCENE, PANEL::JOINTS, PANEL::SENSORS, PANEL::VISUALIZATION, PANEL::MESSAGES})
        sim.set_panel_visible(panel, false);  // more room for the piano
    sim.set_panel_visible(PANEL::ASSISTANT, true);  // it says what the song is
    try
    {
        sim.load_plugin("piano", PIANO_PLUGIN);
    }
    catch (const std::runtime_error& e)
    {
        std::cerr << e.what() << std::endl;
        return 1;
    }
    sim.set_plugin_setting("piano", "song", std::string("ode_to_joy"));
    sim.start_simulation();
    while (!sim.should_close_window())
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
}
