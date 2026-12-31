/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// What a song is: a list of notes

#pragma once
#include <algorithm>
#include <cmath>
#include <map>
#include <sstream>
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
    std::vector<std::pair<double, double>> groups;   // from which beat, how many beats join their short notes. Empty: 1, as usual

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

/**
 * Reads notes as "F#5:1.5 E5 R:2", i.e., the F sharp of the fifth octave during 1.5 beats, an E of half a beat, and a rest of two beats.
 * C4 is the middle C. The | only separate the bars.
 */
inline std::vector<Note> read_notes(const std::string& text)
{
    std::vector<Note> notes;
    double start = 0;
    std::istringstream words(text);
    for (std::string word; words >> word;)
    {
        if (word == "|")
            continue;
        const std::size_t colon = word.find(':');
        const double beats = colon == std::string::npos ? 0.5 : std::stod(word.substr(colon + 1));
        if (word[0] != 'R')
        {
            const std::string names = "C D EF G A B";
            const bool is_sharp = word[1] == '#';
            const int octave = word[is_sharp ? 2 : 1] - '0';
            notes.push_back({12 * (octave + 1) + static_cast<int>(names.find(word[0])) + (is_sharp ? 1 : 0), start, beats, 0, Part::MELODY});
        }
        start += beats;
    }
    return notes;
}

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

/// Two hands can play the same key: it sounds once, with the strongest one, and it goes up before it is played again
inline std::vector<Note> without_overlaps(const std::vector<Note>& notes)
{
    std::map<std::pair<int, double>, Note> by_key;  // in the order of each key
    for (const Note& note : notes)
    {
        const auto [it, is_new] = by_key.insert({{note.key, note.start}, note});
        if (is_new)
            continue;
        const double beats = std::max(it->second.beats, note.beats);
        if (note.strength > it->second.strength)
            it->second = note;
        it->second.beats = beats;
    }
    std::vector<Note> result;
    for (const auto& [place, note] : by_key)
    {
        if (!result.empty() && result.back().key == note.key)
            result.back().beats = std::min(result.back().beats, note.start - result.back().start);
        result.push_back(note);
    }
    return result;
}

/// The beat of the song in which a beat of the score sounds, with the changes of speed: pairs of beat and speed, 1 is that of the song
inline double played(const double& beat, const std::vector<std::pair<double, double>>& speeds)
{
    double result = 0;
    for (std::size_t i = 0; i + 1 < speeds.size() && beat > speeds[i].first; i++)
    {
        const auto& [from, before] = speeds[i];
        const auto& [to, after] = speeds[i + 1];
        const double end = std::min(beat, to), speed = before + (after - before) * (end - from) / (to - from);
        result += std::abs(speed - before) < 1e-9 ? (end - from) / before : (end - from) * std::log(speed / before) / (speed - before);
    }
    return result;
}
