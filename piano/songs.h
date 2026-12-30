/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// The songs that the piano plays. A song is a list of notes, with no order. To add one, write a function that returns it, and add its
// name in songs()

#pragma once
#include <array>
#include <map>
#include <string>
#include <utility>
#include <vector>

struct Note
{
    int key;          // MIDI number: 60 is the middle C, and each one is a semitone
    double start;     // in beats, from the beginning of the song
    double beats;     // how long the key is down
    double strength;  // from 0 to 1
};

struct Song
{
    std::string credits;  // its title and its author, which Cappy says when it starts
    std::vector<Note> notes;
    double beats = 0;       // until it starts again
    double pedal_from = 0;  // the beat from which it uses the pedal, changing it every two beats
};

/**
 * Ode to Joy, of the Symphony No. 9 of Beethoven (1824), in D major. The theme has the phrases A A' B A', of four bars each. This
 * arrangement plays it three times:
 *
 *   1. A A' alone, in low octaves, as the cellos and the double basses of the symphony
 *   2. the whole theme, over broken chords
 *   3. the whole theme in octaves with chords, over a bass that rolls, and at the end in triplets
 *
 * and it ends with its last bars, an arpeggio through the piano, and the last chords.
 */
inline Song ode_to_joy()
{
    using Phrase = std::vector<std::pair<int, double>>;  // keys and beats
    constexpr int A = 57, D = 62, E = 64, F = 66, G = 67, HIGH_A = 69;  // F is sharp
    const Phrase a = {{F, 1}, {F, 1}, {G, 1}, {HIGH_A, 1}, {HIGH_A, 1}, {G, 1}, {F, 1}, {E, 1},
                      {D, 1}, {D, 1}, {E, 1}, {F, 1}, {F, 1.5}, {E, 0.5}, {E, 2}};
    const Phrase a2 = {{F, 1}, {F, 1}, {G, 1}, {HIGH_A, 1}, {HIGH_A, 1}, {G, 1}, {F, 1}, {E, 1},
                       {D, 1}, {D, 1}, {E, 1}, {F, 1}, {E, 1.5}, {D, 0.5}, {D, 2}};
    // Its last note is the first one of the next phrase, which comes one beat early
    const Phrase b = {{E, 1}, {E, 1}, {F, 1}, {D, 1}, {E, 1}, {F, 0.5}, {G, 0.5}, {F, 1}, {D, 1},
                      {E, 1}, {F, 0.5}, {G, 0.5}, {F, 1}, {E, 1}, {D, 1}, {E, 1}, {A, 1}, {F, 2}};
    const Phrase a3(a2.begin() + 1, a2.end());  // after b

    struct Chord
    {
        int root;   // in the lowest octaves
        int third;  // 4 semitones: major, 3: minor
    };
    constexpr Chord D_MAJOR = {38, 4}, A_MAJOR = {33, 4}, G_MAJOR = {31, 4}, B_MINOR = {35, 3}, F_MAJOR = {30, 4};
    using Chords = std::array<Chord, 8>;  // one for each two beats
    const Chords chords_a = {D_MAJOR, D_MAJOR, D_MAJOR, A_MAJOR, B_MINOR, D_MAJOR, D_MAJOR, A_MAJOR};
    const Chords chords_a2 = {D_MAJOR, D_MAJOR, D_MAJOR, A_MAJOR, G_MAJOR, D_MAJOR, A_MAJOR, D_MAJOR};
    const Chords chords_b = {A_MAJOR, D_MAJOR, A_MAJOR, B_MINOR, A_MAJOR, F_MAJOR, B_MINOR, A_MAJOR};

    Song song;
    song.credits = "Ode to Joy, by Ludwig van Beethoven (1824)";
    auto add = [&](const int& key, const double& start, const double& beats, const double& strength) {
        song.notes.push_back({key, start, beats, strength});
    };
    auto melody = [&](const Phrase& phrase, double start, const int& shift, const double& strength) {
        for (const auto& [key, beats] : phrase)
        {
            add(key + shift, start, beats, strength);
            start += beats;
        }
    };
    // The notes of a chord that are between two keys
    auto inside = [](const Chord& chord, const int& low, const int& high) {
        std::vector<int> keys;
        for (int key = low; key <= high; key++)
            for (const int& interval : {0, chord.third, 7})
                if ((key - chord.root - interval) % 12 == 0)
                    keys.push_back(key);
        return keys;
    };

    // 1. Alone
    double start = 0;
    for (const Phrase* phrase : {&a, &a2})
    {
        melody(*phrase, start, -24, 0.35);
        melody(*phrase, start, -12, 0.4);
        start += 16;
    }
    song.pedal_from = start;

    // 2. Over broken chords
    const std::vector<std::pair<const Phrase*, const Chords*>> theme = {{&a, &chords_a}, {&a2, &chords_a2}, {&b, &chords_b}, {&a3, &chords_a2}};
    for (const auto& [phrase, chords] : theme)
    {
        melody(*phrase, start + (phrase == &a3 ? 1 : 0), 12, 0.65);
        for (std::size_t i = 0; i < chords->size(); i++)
        {
            const Chord& chord = (*chords)[i];
            const double half = start + 2 * static_cast<double>(i);
            add(chord.root, half, 2, 0.35);
            const std::array<int, 4> steps = {12, 19, 24 + chord.third, 19};
            for (std::size_t k = 0; k < steps.size(); k++)
                add(chord.root + steps[k], half + 0.5 * static_cast<double>(k), 0.5, 0.2);
        }
        start += 16;
    }

    // 3. In octaves
    for (const auto& [phrase, chords] : theme)
    {
        double time = start + (phrase == &a3 ? 1 : 0);
        for (const auto& [key, beats] : *phrase)
        {
            add(key + 12, time, beats, 0.7);
            add(key + 24, time, beats, 0.9);
            if (beats >= 1)
                for (const int& inner : inside((*chords)[static_cast<std::size_t>((time - start) / 2) % 8], key + 15, key + 21))
                    add(inner, time, beats, 0.35);
            time += beats;
        }
        const bool is_last = phrase == &a3;
        for (std::size_t i = 0; i < chords->size(); i++)
        {
            const Chord& chord = (*chords)[i];
            const double half = start + 2 * static_cast<double>(i);
            if (chord.root - 12 >= 21)  // the lowest key
                add(chord.root - 12, half, 2, 0.6);
            const std::vector<int> steps = is_last ? std::vector<int>{0, 7, 12, 12 + chord.third, 19, 12 + chord.third}
                                                   : std::vector<int>{0, 7, 12, 12 + chord.third};
            const double beats = 2.0 / static_cast<double>(steps.size());
            for (std::size_t k = 0; k < steps.size(); k++)
                add(chord.root + steps[k], half + beats * static_cast<double>(k), beats, k == 0 ? 0.6 : 0.35);
            if (!is_last)
                for (const int& key : inside(chord, 58, 65))
                    add(key, half, 2, 0.25);
        }
        start += 16;
    }

    // The end: the last two bars again, slower
    const std::vector<std::pair<int, double>> end = {{D, 1}, {D, 1}, {E, 1}, {F, 1}, {E, 2.5}, {D, 0.5}, {D, 2}};
    melody(end, start, 12, 0.8);
    melody(end, start, 24, 1);
    const std::vector<std::pair<Chord, double>> last = {{G_MAJOR, 2}, {D_MAJOR, 2}, {A_MAJOR, 3}, {D_MAJOR, 2}};
    for (const auto& [chord, beats] : last)
    {
        add(chord.root, start, beats, 0.7);
        for (const int& key : inside(chord, 50, 66))
            add(key, start, beats, 0.4);
        start += beats;
    }
    double strength = 0.4;
    for (const int& key : inside(D_MAJOR, 38, 98))
    {
        add(key, start, 0.25, strength);
        strength += 0.03;
        start += 0.25;
    }
    for (const double& beats : {1.0, 6.0})
    {
        for (const int& key : {26, 38, 57, 62, 66, 69, 74, 78, 81, 86})
            add(key, start, beats, key < 40 || key > 80 ? 0.9 : 0.6);
        start += 2;
    }
    song.beats = start + 6;
    return song;
}

/// The songs, by the names that the setting has
inline std::map<std::string, Song> songs()
{
    return {{"none", {}}, {"ode_to_joy", ode_to_joy()}};
}
