/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// What the plugin draws: the colors of the keys that are down, and the bars of a song, which fall on them. Everything is a zone of
// mujoco_stage, which is only drawn

#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include <mujoco_stage/Simulator.h>
#include "song.h"

/**
 * Use it only from the main thread.
 */
class Drawing
{
public:
    using Simulator = mujoco_stage::Simulator;
    using DQ = DQ_robotics::DQ;

    static constexpr double LEAD = 6;       // the beats that a bar needs to fall
    static constexpr double HEIGHT = 0.12;  // m that it falls in a beat

    /**
     * @brief The keys of the scene, when it changes
     * @param names Of the bodies, whose origins are at the hinges
     * @param notes Of the same keys
     */
    void set_keys(Simulator& sim, const std::vector<std::string>& names, const std::vector<int>& notes)
    {
        clear(sim);
        names_ = names;
        notes_ = notes;
        positions_.clear();
        if (names.empty())
            return;
        // The first key gives the axes of the piano. It may be down, so its angle is removed
        const double angle = sim.get_joint_positions({names[0]})(0);
        const DQ up = sim.get_body_pose(names[0]) * (std::cos(angle / 2) - std::sin(angle / 2) * DQ_robotics::i_);
        piano_ = up.normalize();
        for (const std::string& name : names)
            positions_.push_back((piano_.conj() * sim.get_body_pose(name)).translation().vec3());
    }

    /// @param parts Who plays each key, or NOBODY if it is up
    void draw_keys(Simulator& sim, const std::vector<Part>& parts)
    {
        for (std::size_t i = 0; i < std::min(parts.size(), names_.size()); i++)
        {
            const std::string name = "piano key " + names_[i];
            const bool is_drawn = keys_.count(name) > 0;
            if (parts[i] == Part::NOBODY && is_drawn)
            {
                sim.remove_zone(name);
                keys_.erase(name);
            }
            else if (parts[i] != Part::NOBODY && !is_drawn)
            {
                // A box that covers the key. See the sizes of the keys in make_piano.py
                const bool is_black = is_black_key(notes_[i]);
                const double front = is_black ? -0.1454 : -0.2004, top = is_black ? 0.0214 : 0.0104, bottom = -0.0104;
                sim.add_zone(name, names_[i], Simulator::TRAIL_SOURCE::BODY, Simulator::ZONE::BOX,
                             {is_black ? 0.0065 : 0.0114, (BACK - front) / 2, (top - bottom) / 2}, color_of(parts[i], is_black, 1),
                             translation(0, (BACK + front) / 2, (top + bottom) / 2));
                sim.set_zone_listed(name, false);
                keys_.insert(name);
            }
        }
    }

    /**
     * @param beat Of the song, now
     * @param longest The beats of a bar. A longer note has several, one after the other, so that they do not rise over the screen
     */
    void draw_bars(Simulator& sim, const Song& song, const double& beat, const double& longest)
    {
        if (positions_.empty())
            return;
        // First the bars that end, then all move at once, and then the new ones
        for (auto it = bars_.begin(); it != bars_.end();)
        {
            if (beat < it->second.end && beat > it->second.start - LEAD)
                ++it;
            else
            {
                sim.remove_zone(it->first);
                it = bars_.erase(it);
            }
        }
        move_frame(sim, FRAME, piano_ * translation(0, 0, -HEIGHT * beat));
        for_each_note(song, beat, beat + LEAD, [&](const std::size_t& n) {
            const Note& note = song.notes[n];
            const bool is_black = is_black_key(note.key);
            for (std::size_t i = 0; i < notes_.size(); i++)
            {
                if (notes_[i] != note.key)
                    continue;
                const double end = note.start + note.beats;
                int piece = 0;
                for (double start = note.start; start < end && start < beat + LEAD; piece++)
                {
                    const double piece_start = start, piece_end = end - start < longest + 0.1 ? end : start + longest;  // no tiny ones
                    start = piece_end;
                    if (piece_end <= beat)
                        continue;
                    // They appear little by little
                    const double opacity = 0.85 * std::clamp((beat - piece_start + LEAD) / 0.8, 0.0, 1.0);
                    const std::string name = "piano bar " + std::to_string(n) + " " + std::to_string(piece) + " " + names_[i];
                    if (const auto bar = bars_.find(name); bar != bars_.end())
                    {
                        if (bar->second.opacity != opacity)
                            sim.set_zone_color(name, color_of(note.part, is_black, opacity));
                        bar->second.opacity = opacity;
                        continue;
                    }
                    const double length = std::max(HEIGHT * (piece_end - piece_start) - (piece_end == end ? 0.004 : 0), 0.002);  // a gap before the next one
                    const Eigen::Vector3d& key = positions_[i];
                    sim.add_zone(name, FRAME, Simulator::TRAIL_SOURCE::REFERENCE_FRAME, Simulator::ZONE::BOX,
                                 {is_black ? 0.0055 : 0.0075, 0.002, length / 2}, color_of(note.part, is_black, opacity),
                                 translation(key(0), key(1) + BACK - (is_black ? 0.012 : 0.006), key(2) + 0.01 + HEIGHT * piece_start + length / 2));
                    sim.set_zone_listed(name, false);  // the panels would list tens of them, which change all the time
                    bars_[name] = {piece_start, piece_end, opacity};
                }
            }
        });
    }

    void clear_bars(Simulator& sim)
    {
        if (!bars_.empty())
            remove_existing(sim, "piano bar ");
        bars_.clear();
    }

    void clear(Simulator& sim)
    {
        remove_existing(sim, "piano ");  // some can have disappeared with their keys
        bars_.clear();
        keys_.clear();
        remove_frame(sim, FRAME);
    }

    bool has_keys() const { return !positions_.empty(); }

    /// Between the first key and the last one, at the height of their hinges. x goes to the high notes and z goes up
    DQ middle() const
    {
        const Eigen::Vector3d p = (positions_.front() + positions_.back()) / 2;
        return piano_ * translation(p(0), p(1), p(2));
    }

    // The screen uses these too

    /// It adds the frame the first time. It is not seen
    static void move_frame(Simulator& sim, const std::string& name, const DQ& pose)
    {
        try
        {
            sim.set_reference_frame_pose(name, pose);
        }
        catch (const std::runtime_error&)
        {
            sim.add_reference_frame(name, 0.01, 0.001, 0, false);
            sim.set_reference_frame_pose(name, pose);
        }
    }

    static void remove_frame(Simulator& sim, const std::string& name)
    {
        try
        {
            sim.remove_reference_frame(name);
        }
        catch (const std::runtime_error&)  // there was none
        {
        }
    }

    static bool is_black_key(const int& note)
    {
        const int n = note % 12;
        return n == 1 || n == 3 || n == 6 || n == 8 || n == 10;
    }

    static Eigen::Vector4d color_of(const Part& part, const bool& is_black, const double& opacity)
    {
        Eigen::Vector4d color(0.75, 0.35, 0.95, opacity);  // a hand, a robot, etc.
        if (part == Part::MELODY)
            color << 1.0, 0.6, 0.1, opacity;
        else if (part == Part::CHORDS)
            color << 0.25, 0.8, 0.4, opacity;
        else if (part == Part::BASS)
            color << 0.2, 0.55, 1.0, opacity;
        if (is_black)
            color.head<3>() *= 0.7;
        return color;
    }

    static DQ translation(const double& x, const double& y, const double& z)
    {
        return 1 + 0.5 * DQ_robotics::E_ * (x * DQ_robotics::i_ + y * DQ_robotics::j_ + z * DQ_robotics::k_);
    }

    static void remove_existing(Simulator& sim, const std::string& prefix)
    {
        for (const std::string& name : sim.get_zone_names())
            if (name.compare(0, prefix.size(), prefix) == 0)
                sim.remove_zone(name);
    }

private:
    struct Bar
    {
        double start, end;  // beats of the song
        double opacity;
    };

    static constexpr const char* FRAME = "piano song";
    static constexpr double BACK = -0.05;   // where the keys are hidden by the case, from their hinges

    std::vector<std::string> names_;
    std::vector<int> notes_;
    DQ piano_{1};                             // the pose of the first key, up
    std::vector<Eigen::Vector3d> positions_;  // of the hinges, in that frame
    std::set<std::string> keys_;              // the zones of the keys that are down
    std::map<std::string, Bar> bars_;         // the zones of the bars
};
