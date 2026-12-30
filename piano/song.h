/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// What a song is: a list of notes, with no order

#pragma once
#include <string>
#include <vector>

// Who plays a key. Each one has its color
enum class Part
{
    NOBODY,
    MELODY,
    CHORDS,
    BASS,
    OTHER  // not the song: a hand, a robot, etc.
};

struct Note
{
    int key;          // MIDI number: 60 is the middle C, and each one is a semitone
    double start;     // in beats, from the beginning of the song
    double beats;     // how long the key is down
    double strength;  // from 0 to 1
    Part part;
};

constexpr double NO_PEDAL = 1e9;

struct Song
{
    std::string credits;  // its title and its author, which Cappy says when it starts
    std::vector<Note> notes;
    double beats = 0;       // until it starts again
    double tempo = 110;     // beats per minute
    double pedal_from = 0;  // the beat from which it uses the pedal, changing it every two beats. NO_PEDAL: never
};
