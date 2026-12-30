/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// What a song is: a list of notes

#pragma once
#include <algorithm>
#include <string>
#include <utility>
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
    std::vector<std::pair<double, double>> pedals;  // or from when to when it is down
    double longest = 0;                             // the beats of its longest note. See prepare()

    // For the score. Its beats are not those of above if the speed changes: pairs of them, in order. Empty: they are the same
    std::vector<std::pair<double, double>> score_beats;
    std::vector<std::pair<double, int>> signatures;  // the sharps from each beat of the score, or the flats if it is negative
    std::vector<std::pair<double, double>> bars;     // from which beat of the score they are counted, and their beats. Empty: 4

    /// The beat of the score, for one of the song
    double written(const double& beat) const
    {
        if (score_beats.size() < 2)
            return beat;
        auto next = std::upper_bound(score_beats.begin(), score_beats.end(), beat, [](const double& b, const auto& pair) { return b < pair.first; });
        next = std::clamp(next, score_beats.begin() + 1, score_beats.end() - 1);
        const auto& [from, score_from] = *(next - 1);
        const auto& [to, score_to] = *next;
        return to > from ? score_from + (score_to - score_from) * (beat - from) / (to - from) : score_from;
    }

    /// From which beat the bars are counted there, and the beats of each one
    std::pair<double, double> bar_at(const double& score_beat) const
    {
        std::pair<double, double> result = bars.empty() ? std::pair(0.0, 4.0) : bars.front();
        for (const auto& bar : bars)
            if (bar.first <= score_beat + 0.04)
                result = bar;
        return result;
    }
};

/// Puts the notes in order, so that those of a moment are found at once
inline Song prepare(Song song)
{
    std::stable_sort(song.notes.begin(), song.notes.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    for (const Note& note : song.notes)
        song.longest = std::max(song.longest, note.beats);
    return song;
}

/// Calls the function with the index of each note that can sound between these beats, and maybe with that of some others
template <class Function>
void for_each_note(const Song& song, const double& from, const double& to, const Function& function)
{
    auto is_before = [](const Note& note, const double& beat) { return note.start < beat; };
    const auto first = std::lower_bound(song.notes.begin(), song.notes.end(), from - song.longest, is_before);
    for (auto note = first; note != song.notes.end() && note->start <= to; ++note)
        function(static_cast<std::size_t>(note - song.notes.begin()));
}
