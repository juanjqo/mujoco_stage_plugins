/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <utility>
#include <vector>
#include "song.h"

namespace canon
{
// The keys of D major: F and C are sharp
constexpr int B3 = 59, D4 = 62, E4 = 64, F4 = 66, G4 = 67, A4 = 69, B4 = 71, C5 = 73, D5 = 74, E5 = 76, F5 = 78, G5 = 79, A5 = 81, B5 = 83;

struct Chord
{
    int root;   // in the lowest octaves
    int third;  // 4 semitones: major, 3: minor
};
using Ground = std::array<Chord, 8>;  // the chords that are repeated, of two beats each
using Line = std::vector<std::pair<int, double>>;  // keys and beats

constexpr double GROUND = 16;  // beats

// The bass of Pachelbel, and the same one in B minor
constexpr Ground MAJOR = {{{38, 4}, {33, 4}, {35, 3}, {30, 3}, {31, 4}, {26, 4}, {31, 4}, {33, 4}}};
constexpr Ground MINOR = {{{35, 3}, {30, 3}, {31, 4}, {38, 4}, {28, 3}, {35, 3}, {28, 3}, {30, 4}}};

inline Line line(const std::vector<int>& keys, const std::vector<double>& rhythm)
{
    Line result;
    for (std::size_t i = 0; i < keys.size(); i++)
        result.emplace_back(keys[i], rhythm[i % rhythm.size()]);
    return result;
}

/// The notes of a chord that are between two keys
inline std::vector<int> inside(const Chord& chord, const int& low, const int& high)
{
    std::vector<int> keys;
    for (int key = low; key <= high; key++)
        for (const int& interval : {0, chord.third, 7})
            if ((key - chord.root - interval) % 12 == 0)
                keys.push_back(key);
    return keys;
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
}  // namespace canon

/**
 * Canon in D, of Pachelbel. Eight chords are repeated from the beginning to the end, and each voice plays what the previous one played
 * one turn before. The voices are those of Pachelbel, and this arrangement makes them grow, one turn after the other:
 *
 *   1. the bass alone, and then the voices that come in, each one faster than the previous one
 *   2. a dark part in B minor, with the bass that beats
 *   3. a long climb over the same low key, A
 *   4. all the piano: the first voice in chords, over the fastest one and over arpeggios that go through the keys
 */
inline Song canon_in_d()
{
    using namespace canon;
    // The voices, one turn each
    const std::vector<double> fast = {0.5, 0.25, 0.25, 0.5, 0.25, 0.25, 0.25, 0.25, 0.25, 0.25, 0.25, 0.25, 0.25, 0.25};
    const Line first = line({F5, E5, D5, C5, B4, A4, B4, C5}, {2});
    const Line second = line({D5, C5, B4, A4, G4, F4, G4, E4}, {2});
    const Line third = line({D4, F4, A4, G4, F4, D4, F4, E4, D4, B3, D4, A4, G4, B4, A4, G4}, {1});
    const Line fourth = line({F4, D4, E4, C5, D5, F5, A5, A4, B4, G4, A4, F4, D4, D5, D5, C5}, {1});
    const Line fifth = line({D5, C5, D5, D4, C5 - 12, A4, E4, F4, D4, D5, C5, B4, C5, F5, A5, B5,
                             G5, F5, E5, G5, F5, E5, D5, C5, B4, A4, G4, F4, E4, G4, F4, E4}, {0.5});
    const Line sixth = line({D4, E4, F4, G4, A4, E4, A4, G4, F4, B4, A4, G4, A4, G4, F4, E4,
                             D4, B3, B4, C5, D5, C5, B4, A4, G4, F4, E4, B4, A4, B4, A4, G4}, {0.5});
    const Line seventh = line({A5, F5, G5, A5, F5, G5, A5, A4, B4, C5, D5, E5, F5, G5,
                               F5, D5, E5, F5, F4, G4, A4, B4, A4, G4, A4, F4, G4, A4,
                               G4, B4, A4, G4, F4, E4, F4, E4, D4, E4, F4, G4, A4, B4,
                               G4, B4, A4, B4, C5, D5, A4, B4, C5, D5, E5, F5, G5, A5}, fast);
    const Line eighth = line({F5, D5, E5, F5, E5, D5, E5, C5, D5, E5, F5, E5, D5, C5,
                              D5, B4, C5, D5, D4, E4, F4, G4, F4, E4, F4, D5, C5, D5,
                              B4, D5, C5, B4, A4, G4, A4, G4, F4, G4, A4, B4, C5, D5,
                              B4, D5, C5, D5, C5, B4, C5, D5, E5, D5, C5, D5, B4, C5}, fast);
    const Line dark = line({D5, C5, B4, A4, G4, F4, G4, A4 + 1}, {2});  // the first one, in B minor

    Song song;
    std::vector<Note> notes;
    double start = 0;  // of this turn, in the score
    auto add = [&](const int& key, const double& at, const double& beats, const double& strength, const Part& part) {
        if (key >= 21 && key <= 108)  // the keys of the piano
            notes.push_back({key, start + at, beats, std::clamp(strength, 0.1, 1.0), part});
    };
    auto play = [&](const Line& voice, const int& shift, const double& strength, const Part& part = Part::MELODY) {
        double at = 0;
        for (const auto& [key, beats] : voice)
        {
            add(key + shift, at, beats, strength, part);
            at += beats;
        }
    };
    // Calls it with each chord of the turn, when it starts, and how far it is, from 0 to 1
    auto each_chord = [](const Ground& ground, const auto& function) {
        for (std::size_t i = 0; i < ground.size(); i++)
            function(ground[i], 2 * static_cast<double>(i), static_cast<double>(i) / 8);
    };
    // The left hand: the notes of each chord, from its root
    auto roll = [&](const Ground& ground, const int& count, const double& strength) {
        each_chord(ground, [&](const Chord& chord, const double& at, const double&) {
            const std::array<int, 8> steps = {0, 7, 12, 12 + chord.third, 19, 12 + chord.third, 12, 7};
            for (int k = 0; k < count; k++)
                add(chord.root + steps[static_cast<std::size_t>(k)], at + 2.0 * k / count, 2.0 / count, k == 0 ? strength + 0.2 : strength, Part::BASS);
        });
    };
    auto low_octaves = [&](const Ground& ground, const std::vector<std::pair<double, double>>& rhythm, const double& strength) {
        each_chord(ground, [&](const Chord& chord, const double& at, const double&) {
            for (const auto& [when, beats] : rhythm)
                for (const int& octave : {-12, 0})
                    add(chord.root + octave, at + when, beats, strength, Part::BASS);
        });
    };
    auto chords = [&](const Ground& ground, const int& low, const int& high, const std::vector<std::pair<double, double>>& rhythm,
                      const double& strength) {
        each_chord(ground, [&](const Chord& chord, const double& at, const double&) {
            for (const auto& [when, beats] : rhythm)
                for (const int& key : inside(chord, low, high))
                    add(key, at + when, beats, strength, Part::CHORDS);
        });
    };
    const std::vector<std::pair<double, double>> whole = {{0, 2}}, gallop = {{0, 0.75}, {0.75, 0.75}, {1.5, 0.5}},
                                                 beats_of_heart = {{0, 0.5}, {0.5, 0.5}, {1.5, 0.5}};

    // 1. The bass, and the voices that come in
    low_octaves(MAJOR, whole, 0.25);
    start += GROUND;

    low_octaves(MAJOR, whole, 0.25);
    play(first, 0, 0.4);
    start += GROUND;

    roll(MAJOR, 4, 0.2);
    play(second, 12, 0.45);
    play(first, 0, 0.3, Part::CHORDS);
    start += GROUND;

    roll(MAJOR, 4, 0.22);
    play(third, 12, 0.5);
    play(second, 0, 0.3, Part::CHORDS);
    start += GROUND;

    roll(MAJOR, 4, 0.25);
    play(fourth, 12, 0.55);
    play(third, 0, 0.3, Part::CHORDS);
    start += GROUND;

    roll(MAJOR, 4, 0.3);
    play(fifth, 12, 0.6);
    play(fourth, 0, 0.32, Part::CHORDS);
    start += GROUND;

    roll(MAJOR, 4, 0.33);
    play(sixth, 12, 0.62);
    play(sixth, 24, 0.5);
    play(first, 0, 0.4, Part::CHORDS);
    start += GROUND;

    roll(MAJOR, 4, 0.36);
    low_octaves(MAJOR, whole, 0.5);
    play(seventh, 12, 0.72);
    play(first, 0, 0.42, Part::CHORDS);
    start += GROUND;

    roll(MAJOR, 4, 0.4);
    low_octaves(MAJOR, whole, 0.6);
    play(eighth, 12, 0.78);
    play(seventh, 0, 0.45, Part::CHORDS);
    start += GROUND;

    // 2. In B minor
    const double dark_start = start;
    low_octaves(MINOR, beats_of_heart, 0.3);
    play(dark, -12, 0.4);
    start += GROUND;

    low_octaves(MINOR, beats_of_heart, 0.45);
    play(dark, 0, 0.55);
    play(dark, -12, 0.45);
    each_chord(MINOR, [&](const Chord& chord, const double& at, const double& progress) {
        const std::vector<int> keys = inside(chord, 74, 86);
        for (std::size_t k = 0; k < 8; k++)  // up and down
            add(keys[k % 4 < 3 ? k % 4 : 1], at + 0.25 * static_cast<double>(k), 0.25, 0.2 + 0.25 * progress, Part::CHORDS);
    });
    start += GROUND;

    // 3. The climb: a scale that goes up, as the first voice goes down, over the same A
    const double climb_start = start;
    const std::vector<std::vector<int>> climb = {{61, 64, 69}, {62, 67, 71}, {64, 69, 73}, {66, 71, 74},
                                                 {69, 73, 76}, {69, 74, 78}, {73, 76, 79}, {73, 76, 79, 81}};
    for (std::size_t i = 0; i < climb.size(); i++)
    {
        const double at = 2 * static_cast<double>(i), strength = 0.3 + 0.08 * static_cast<double>(i);
        const int count = i < 4 ? 4 : 8;  // the bass beats twice as fast in the second half
        for (int k = 0; k < count; k++)
        {
            add(21, at + 2.0 * k / count, 2.0 / count, strength, Part::BASS);
            add(33, at + 2.0 * k / count, 2.0 / count, strength, Part::BASS);
        }
        if (i + 1 == climb.size())
            break;  // then, only the scale
        for (int k = 0; k < 4; k++)
            for (const int& key : climb[i])
                add(key, at + 0.5 * k, 0.5, strength, key == climb[i].back() ? Part::MELODY : Part::CHORDS);
        add(climb[i].back() + 12, at, 2, strength + 0.1, Part::MELODY);
    }
    for (const int& key : climb.back())
        add(key, 14, 0.5, 0.8, Part::CHORDS);
    const std::array<int, 7> scale = {0, 2, 4, 5, 7, 9, 10};  // from A, in D major
    for (int k = 0; k < 16; k++)
        for (const int& octave : {57, 69})
            add(octave + 12 * (k / 7) + scale[static_cast<std::size_t>(k % 7)], 14 + 0.125 * k, 0.25, 0.6 + 0.025 * k, Part::MELODY);
    start += GROUND;

    // 4. All the piano
    const double top_start = start;
    roll(MAJOR, 8, 0.5);
    low_octaves(MAJOR, whole, 0.95);
    chords(MAJOR, 62, 74, gallop, 0.5);
    play(first, 0, 0.8);
    play(first, 12, 1);
    start += GROUND;

    roll(MAJOR, 8, 0.45);
    low_octaves(MAJOR, gallop, 0.85);
    chords(MAJOR, 57, 68, whole, 0.5);
    play(seventh, 0, 0.65);
    play(seventh, 12, 1);
    start += GROUND;

    low_octaves(MAJOR, gallop, 0.95);
    chords(MAJOR, 50, 62, gallop, 0.55);
    play(first, 0, 0.85);
    play(first, 12, 1);
    play(second, 12, 0.8);
    each_chord(MAJOR, [&](const Chord& chord, const double& at, const double&) {
        const std::vector<int> keys = inside(chord, 64, 105);
        const bool goes_down = std::fmod(at, 4) > 1;
        for (std::size_t k = 0; k < 10; k++)
            add(keys[goes_down ? 9 - k : k], at + 0.2 * static_cast<double>(k), 0.4, 0.6, Part::CHORDS);
    });
    start += GROUND;

    // The end: the last chords again, slower, all the keys of D from the highest one to the lowest one, and the last chord
    const double end_start = start;
    const Chord d = MAJOR[0], g = MAJOR[4], a = MAJOR[7];
    const std::vector<std::pair<Chord, int>> last = {{g, B5}, {d, A5}, {g, B5}, {a, C5 + 12}};
    double at = 0;
    for (const auto& [chord, key] : last)
    {
        for (const int& low : {chord.root - 12, chord.root})
            add(low, at, 2, 1, Part::BASS);
        for (const int& inner : inside(chord, 50, key - 1))
            add(inner, at, 2, 0.55, Part::CHORDS);
        add(key, at, 2, 1, Part::MELODY);
        add(key + 12, at, 2, 1, Part::MELODY);
        at += 2;
    }
    std::vector<int> cascade = inside(d, 26, 102);
    std::reverse(cascade.begin(), cascade.end());
    for (const int& key : cascade)
    {
        add(key, at, 0.4, 0.75, key < 50 ? Part::BASS : key < 74 ? Part::CHORDS : Part::MELODY);
        at += 0.2;
    }
    at = std::ceil(at);
    const double last_chord = at;
    for (const int& key : {26, 38, 45, 50, 57, 62, 66, 69, 74, 78, 81, 86, 90})
        add(key, at, 7, key < 40 || key > 80 ? 1 : 0.7, key < 48 ? Part::BASS : key > 80 ? Part::MELODY : Part::CHORDS);
    const double end = start + at + 8;

    // The speed changes: it waits a bit before B minor, runs in the climb, and is broad at the end
    const std::vector<std::pair<double, double>> speeds = {
        {0, 1}, {dark_start - 2, 1.04}, {dark_start, 0.8}, {dark_start + 0.01, 0.95}, {climb_start, 1}, {top_start - 2, 1.15}, {top_start, 0.9},
        {top_start + 0.01, 1.1}, {end_start, 1.1}, {end_start + 8, 0.7}, {end_start + 8.01, 1}, {start + last_chord, 0.8}, {end, 0.8}};
    for (Note note : without_overlaps(notes))
    {
        const double from = played(note.start, speeds), to = played(note.start + note.beats, speeds);
        note.start = from;
        note.beats = to - from;
        song.notes.push_back(note);
    }
    // The pedal changes with each chord. In the climb and in the cascade, there is only one
    song.pedal_from = NO_PEDAL;
    auto pedal = [&](const double& from, const double& to) { song.pedals.emplace_back(played(from + 0.15, speeds), played(to, speeds)); };
    for (double beat = 0; beat < end_start + 8; beat += 2)
        pedal(beat, beat + 2);
    pedal(end_start + 8, start + last_chord);
    pedal(start + last_chord, end);

    song.credits = "Canon in D, by Johann Pachelbel (c. 1690). Arrangement by Claude";
    song.tempo = 96;
    song.beats = played(end, speeds);
    song.signatures = {{0, 2}};
    for (double beat = 0; beat <= end; beat += 0.5)
        song.score_beats.emplace_back(played(beat, speeds), beat);
    return song;
}
