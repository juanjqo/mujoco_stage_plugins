/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// A screen on the piano with the score of the song, which passes from right to left. See score.h for what it says. As the bars, it is
// made of zones of mujoco_stage, which are only drawn

#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <mujoco_stage/Simulator.h>
#include "drawing.h"
#include "score.h"
#include "song.h"

/**
 * Use it only from the main thread.
 */
class Screen
{
public:
    using Simulator = Drawing::Simulator;
    using DQ = Drawing::DQ;

    static constexpr double LONGEST_BAR = 2;  // beats. The bars fall from behind the screen, which hides one of this length

    /**
     * @param middle The pose of the middle of the piano, at the height of the hinges of its keys
     * @param song It must not change
     * @param beat Of the song, now
     * @param has_bars The screen is then over the keys and the bars fall from behind it. Otherwise, it is just on the piano
     */
    void draw(Simulator& sim, const DQ& middle, const std::shared_ptr<const Song>& song, const double& beat, const bool& has_bars)
    {
        if (song != song_ || has_bars != has_bars_)
        {
            clear(sim);
            song_ = song;
            has_bars_ = has_bars;
            ink_ = score::write(*song);
            for (const score::Ink& ink : ink_)
                longest_ = std::max(longest_, ink.right - ink.left);
        }
        if (ink_.empty())
            return;
        const double now = song->written(beat), scroll = NOW - score::BEAT * now;  // from the score to the screen
        const double height = has_bars ? BARS : 0.09, lean = has_bars ? 0 : 0.3;
        pose_ = middle * Drawing::translation(0, has_bars ? -0.09 : 0.03, height) * turn(-lean, DQ_robotics::i_) *
                Drawing::translation(0, 0, -score::BOTTOM + BORDER);
        if (!has_paper_)
            draw_paper(sim, height);
        const int signature = score::value_at(song->signatures, now, 0);
        if (!has_clefs_ || signature != signature_)
            draw_clefs(sim, signature);

        // First those that end, then all move at once, and then the new ones
        for (auto it = drawn_.begin(); it != drawn_.end();)
        {
            if (opacity_of(ink_[it->first], scroll) > 0)
                ++it;
            else
            {
                sim.remove_zone(name_of(it->first));
                it = drawn_.erase(it);
            }
        }
        Drawing::move_frame(sim, SCORE, pose_ * Drawing::translation(scroll, 0, 0));
        const auto first = std::lower_bound(ink_.begin(), ink_.end(), CLEFS - scroll - longest_,
                                            [](const score::Ink& ink, const double& x) { return ink.left < x; });
        for (auto it = first; it != ink_.end() && it->left + scroll < RIGHT; ++it)
        {
            const double opacity = opacity_of(*it, scroll);
            if (opacity <= 0)
                continue;
            const std::size_t i = static_cast<std::size_t>(it - ink_.begin());
            const bool is_note = it->note != score::NO_NOTE;
            const Note note = is_note ? song->notes[it->note] : Note{};
            const State state{opacity, is_note && beat >= note.start && beat < note.start + note.beats};
            const auto [drawn, is_new] = drawn_.insert({i, state});
            if (!is_new && drawn->second.opacity == state.opacity && drawn->second.sounds == state.sounds)
                continue;
            Eigen::Vector4d color = it->is_paper ? PAPER : INK;
            if (is_note)
            {
                color = Drawing::color_of(note.part, false, 1);
                if (!state.sounds)
                    color.head<3>() *= 0.45;  // it lights up when it sounds
            }
            color(3) = opacity;
            if (is_new)
                add(sim, name_of(i), SCORE, *it, color);
            else
                sim.set_zone_color(name_of(i), color);
            if (is_note && (is_new ? state.sounds : state.sounds != drawn->second.sounds))
                sim.set_zone_size(name_of(i), {it->size * (state.sounds ? 1.35 : 1), THIN, 0});
            drawn->second = state;
        }
    }

    void clear(Simulator& sim)
    {
        if (song_)
        {
            Drawing::remove_existing(sim, "piano score ");
            Drawing::remove_frame(sim, SCORE);
            Drawing::remove_frame(sim, FRAME);
        }
        *this = Screen();
    }

private:
    struct State
    {
        double opacity;
        bool sounds;
    };

    static constexpr const char* FRAME = "piano screen";
    static constexpr const char* SCORE = "piano score";
    // In m. The screen has x to the right and z up, from its middle, and y goes away from who looks at it
    static constexpr double RIGHT = 0.62, LEFT = -RIGHT, BORDER = 0.012;
    static constexpr double CLEFS = LEFT + 0.055;                                    // where the signature starts
    static constexpr double NOW = LEFT + 0.23;                                       // where the notes sound
    static constexpr double FADE = 0.07;                                             // the notes appear and disappear little by little
    static constexpr double BARS = Drawing::LEAD * Drawing::HEIGHT - 0.03;           // the height
    static constexpr double LIFT = 0.0015;                                           // of what is on it, from the paper
    static constexpr double THIN = 0.0002;                                           // half of the thickness of what is on the paper
    inline static const Eigen::Vector4d PAPER{0.98, 0.96, 0.90, 1}, INK{0.05, 0.05, 0.07, 1};

    static std::string name_of(const std::size_t& i) { return "piano score ink " + std::to_string(i); }

    static DQ turn(const double& angle, const DQ& axis) { return std::cos(angle / 2) + std::sin(angle / 2) * axis; }

    /// 0 if it is out of the paper
    double opacity_of(const score::Ink& ink, const double& scroll) const
    {
        const double after_clefs = CLEFS + 0.01 + 1.1 * score::GAP * std::abs(signature_);
        const double inside = std::min(RIGHT - (ink.right + scroll), ink.left + scroll - after_clefs);
        return std::clamp(std::ceil(inside / FADE * 10) / 10, 0.0, 1.0);  // in steps, since each change has a cost
    }

    static void add_box(Simulator& sim, const std::string& name, const Eigen::Vector3d& size, const Eigen::Vector4d& color, const DQ& pose,
                        const char* frame = FRAME)
    {
        sim.add_zone(name, frame, Simulator::TRAIL_SOURCE::REFERENCE_FRAME, Simulator::ZONE::BOX, size, color, pose);
        sim.set_zone_listed(name, false);
    }

    static void add(Simulator& sim, const std::string& name, const char* frame, const score::Ink& ink, const Eigen::Vector4d& color)
    {
        // What is in front is closer to who looks at it
        const DQ place = Drawing::translation(ink.x, -LIFT - 0.0015 * ink.level, ink.y);
        if (ink.shape == score::Ink::SHAPE::LINE)
        {
            add_box(sim, name, {ink.size, THIN, ink.thickness / 2}, color, place * turn(-ink.angle, DQ_robotics::j_), frame);
            return;
        }
        // A disc that looks at the front. That of a note is an oval, i.e., a disc that is seen from one side
        DQ pose = place * turn(score::PI / 2, DQ_robotics::i_);
        if (ink.shape == score::Ink::SHAPE::HEAD)
            pose = Drawing::translation(0, -0.0055, 0) * place * turn(-0.4, DQ_robotics::j_) * turn(score::PI / 2 - 0.8, DQ_robotics::i_);
        sim.add_zone(name, frame, Simulator::TRAIL_SOURCE::REFERENCE_FRAME, Simulator::ZONE::CYLINDER, {ink.size, THIN, 0}, color, pose);
        sim.set_zone_listed(name, false);
    }

    void draw_paper(Simulator& sim, const double& height)
    {
        Drawing::move_frame(sim, FRAME, pose_);
        const double middle = (score::TOP + score::BOTTOM) / 2, half = (score::TOP - score::BOTTOM) / 2;
        const Eigen::Vector4d black(0.05, 0.05, 0.06, 1);
        add_box(sim, "piano score paper", {RIGHT, 0.002, half}, PAPER, Drawing::translation(0, 0.002, middle));
        add_box(sim, "piano score frame", {RIGHT + BORDER, 0.006, half + BORDER}, black, Drawing::translation(0, 0.011, middle));
        for (const double& side : {-1.0, 1.0})  // what holds it, on the sides of the case
            add_box(sim, side < 0 ? "piano score left post" : "piano score right post", {0.006, 0.004, height / 2}, black,
                    Drawing::translation(side * 0.6245, 0.011, score::BOTTOM - BORDER - height / 2));
        for (const bool& is_treble : {true, false})
            for (int i = 0; i < 5; i++)
                add_box(sim, "piano score line " + std::to_string(is_treble ? i : i + 5), {RIGHT - 0.008, THIN, score::LINE / 2}, {0.45, 0.45, 0.48, 1},
                        Drawing::translation(0, -LIFT, score::height((is_treble ? score::E4 : score::G2) + 2 * i, is_treble)));
        // Where the notes sound
        const double top = score::height(score::F5, true) + 2 * score::GAP, bottom = score::height(score::G2, false) - 2 * score::GAP;
        add_box(sim, "piano score now", {0.009, THIN, (top - bottom) / 2}, {1.0, 0.75, 0.3, 0.45}, Drawing::translation(NOW, -LIFT / 2, (top + bottom) / 2));
        has_paper_ = true;
    }

    void draw_clefs(Simulator& sim, const int& signature)
    {
        Drawing::remove_existing(sim, "piano score clef ");
        score::Pen pen;
        score::write_clefs(pen, LEFT + 0.028);
        score::write_signature(pen, CLEFS, signature);
        for (std::size_t i = 0; i < pen.ink.size(); i++)
            add(sim, "piano score clef " + std::to_string(i), FRAME, pen.ink[i], INK);
        signature_ = signature;
        has_clefs_ = true;
    }

    std::shared_ptr<const Song> song_;
    bool has_bars_ = false;
    std::vector<score::Ink> ink_;           // of the song, in order
    double longest_ = 0;                    // m
    std::map<std::size_t, State> drawn_;    // what is on the paper now
    DQ pose_{1};
    bool has_paper_ = false, has_clefs_ = false;
    int signature_ = 0;                     // the one at the beginning of the lines
};
