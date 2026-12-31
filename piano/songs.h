/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// The songs that the piano plays. To add one, write a function that returns it, and add its name in songs() and in the setting

#pragma once
#include <array>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include "canon_in_d.h"
#include "fur_elise.h"
#include "jingle_bells.h"
#include "ninth_symphony.h"
#include "rondo_alla_turca.h"
#include "song.h"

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
    song.credits = "Ode to Joy, by Ludwig van Beethoven (1824). Arrangement by Claude";
    auto add = [&](const int& key, const double& start, const double& beats, const double& strength, const Part& part) {
        song.notes.push_back({key, start, beats, strength, part});
    };
    auto melody = [&](const Phrase& phrase, double start, const int& shift, const double& strength,
                      const Part& part = Part::MELODY) {
        for (const auto& [key, beats] : phrase)
        {
            add(key + shift, start, beats, strength, part);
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
        melody(*phrase, start, -24, 0.35, Part::BASS);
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
            add(chord.root, half, 2, 0.35, Part::BASS);
            const std::array<int, 4> steps = {12, 19, 24 + chord.third, 19};
            for (std::size_t k = 0; k < steps.size(); k++)
                add(chord.root + steps[k], half + 0.5 * static_cast<double>(k), 0.5, 0.2, Part::CHORDS);
        }
        start += 16;
    }

    // 3. In octaves
    for (const auto& [phrase, chords] : theme)
    {
        double time = start + (phrase == &a3 ? 1 : 0);
        for (const auto& [key, beats] : *phrase)
        {
            add(key + 12, time, beats, 0.7, Part::MELODY);
            add(key + 24, time, beats, 0.9, Part::MELODY);
            if (beats >= 1)
                for (const int& inner : inside((*chords)[static_cast<std::size_t>((time - start) / 2) % 8], key + 15, key + 21))
                    add(inner, time, beats, 0.35, Part::CHORDS);
            time += beats;
        }
        const bool is_last = phrase == &a3;
        for (std::size_t i = 0; i < chords->size(); i++)
        {
            const Chord& chord = (*chords)[i];
            const double half = start + 2 * static_cast<double>(i);
            if (chord.root - 12 >= 21)  // the lowest key
                add(chord.root - 12, half, 2, 0.6, Part::BASS);
            const std::vector<int> steps = is_last ? std::vector<int>{0, 7, 12, 12 + chord.third, 19, 12 + chord.third}
                                                   : std::vector<int>{0, 7, 12, 12 + chord.third};
            const double beats = 2.0 / static_cast<double>(steps.size());
            for (std::size_t k = 0; k < steps.size(); k++)
                add(chord.root + steps[k], half + beats * static_cast<double>(k), beats, k == 0 ? 0.6 : 0.35, Part::BASS);
            if (!is_last)
                for (const int& key : inside(chord, 58, 65))
                    add(key, half, 2, 0.25, Part::CHORDS);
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
        add(chord.root, start, beats, 0.7, Part::BASS);
        for (const int& key : inside(chord, 50, 66))
            add(key, start, beats, 0.4, Part::CHORDS);
        start += beats;
    }
    double strength = 0.4;
    for (const int& key : inside(D_MAJOR, 38, 98))
    {
        add(key, start, 0.25, strength, key < 60 ? Part::BASS : Part::MELODY);
        strength += 0.03;
        start += 0.25;
    }
    for (const double& beats : {1.0, 6.0})
    {
        for (const int& key : {26, 38, 57, 62, 66, 69, 74, 78, 81, 86})
            add(key, start, beats, key < 40 || key > 80 ? 0.9 : 0.6,
                key < 40 ? Part::BASS : key > 80 ? Part::MELODY : Part::CHORDS);
        start += 2;
    }
    song.beats = start + 6;
    song.signatures = {{0, 2}};
    return song;
}

/**
 * Rondo alla Turca, the last movement of the Piano Sonata No. 11 (K. 331) of Mozart, in A minor and A major. The notes are those of
 * the score, with its repetitions. See make_rondo.py.
 */
inline Song rondo()
{
    using namespace rondo_alla_turca;
    Song song;
    song.credits = "Rondo alla Turca, by Wolfgang Amadeus Mozart (c. 1783)";
    song.tempo = 132;
    song.pedal_from = NO_PEDAL;
    song.bars = {{1, 2}};  // the first beat is before the first bar
    auto add = [&song](const Section& section, const double& beats, const int& sharps) {
        song.signatures.emplace_back(song.beats, sharps);
        for (Note note : section.notes)
        {
            if (note.start >= beats)
                continue;
            note.start += song.beats;
            song.notes.push_back(note);
        }
        song.beats += beats;
    };
    const std::vector<std::pair<const Section*, int>> sections = {{&A_SECTION, 0}, {&B_SECTION, 0}, {&C_SECTION, 3}, {&D_SECTION, 3},
                                                                  {&E_SECTION, 3}, {&C_SECTION, 3}, {&A_SECTION, 0}, {&B_SECTION, 0}};
    for (const auto& [section, sharps] : sections)
        for (int k = 0; k < 2; k++)
            add(*section, section->beats, sharps);
    add(BROKEN_SECTION, BROKEN_SECTION.beats, 3);
    add(BROKEN_SECTION, BROKEN_SECTION.beats - 1, 3);  // the second time, the coda comes instead of its last beat
    add(CODA_SECTION, CODA_SECTION.beats, 3);
    return song;
}

/**
 * Für Elise (WoO 59) of Beethoven, in A minor. The notes, their repetitions and the pedal are those of the score. See make_fur_elise.py.
 * How strong they are, and the small changes of speed, are of this version: the score only asks for a very soft beginning.
 */
inline Song fur_elise()
{
    using namespace fur_elise_score;
    constexpr double END = BEATS + 2.5;
    using Curve = std::vector<std::pair<double, double>>;  // beats of the score and values
    const Curve strengths = {{0, 0.38}, {24, 0.38}, {26, 0.5}, {31, 0.42}, {33, 0.36}, {45, 0.38}, {47, 0.5}, {52, 0.42}, {54, 0.36}, {66, 0.36},
                             {66.5, 0.5}, {76, 0.6}, {84, 0.6}, {87, 0.4}, {90, 0.36}, {101, 0.38}, {103, 0.5}, {108, 0.42}, {110, 0.36},
                             {120, 0.42}, {132, 0.72}, {144, 0.6}, {146.5, 0.45}, {147.5, 0.35}, {151.5, 0.6}, {155, 0.36}, {167, 0.38},
                             {169, 0.5}, {174, 0.42}, {176, 0.36}, {END, 0.3}};
    const Curve speeds = {{0, 1}, {84, 1}, {88, 0.85}, {90, 0.92}, {92, 1}, {144, 1}, {147, 0.88}, {147.5, 1}, {151.5, 1.08},
                          {155, 0.78}, {157, 1}, {182, 1}, {187, 0.72}, {END, 0.72}};
    auto strength_at = [&strengths](const double& beat) {
        std::size_t i = 1;
        while (i + 1 < strengths.size() && strengths[i].first < beat)
            i++;
        const auto& [from, before] = strengths[i - 1];
        const auto& [to, after] = strengths[i];
        return before + (after - before) * (beat - from) / (to - from);
    };
    Song song;
    song.credits = "Für Elise, by Ludwig van Beethoven (1810)";
    song.tempo = 72;
    for (const auto& [key, start, beats, part] : NOTES)
    {
        const double from = played(start, speeds);
        const Part who = part == 'M' ? Part::MELODY : part == 'C' ? Part::CHORDS : Part::BASS;
        song.notes.push_back({key, from, played(start + beats, speeds) - from, strength_at(start) * (part == 'M' ? 1 : 0.72), who});
    }
    song.pedal_from = NO_PEDAL;
    for (const auto& [from, to] : PEDALS)
        song.pedals.emplace_back(played(from, speeds), played(to, speeds));
    song.beats = played(END, speeds);
    song.signatures = {{0, 0}};
    song.bars = {{0.5, 1.5}};  // the first two notes are before the first bar
    for (double beat = 0; beat <= END; beat += 0.25)
        song.score_beats.emplace_back(played(beat, speeds), beat);
    return song;
}

/// The songs, by the names that the setting has
inline std::map<std::string, std::shared_ptr<const Song>> songs()
{
    std::map<std::string, std::shared_ptr<const Song>> result;
    result["none"] = std::make_shared<Song>();
    result["ode_to_joy"] = std::make_shared<Song>(prepare(ode_to_joy()));
    result["rondo_alla_turca"] = std::make_shared<Song>(prepare(rondo()));
    result["canon_in_d"] = std::make_shared<Song>(prepare(canon_in_d()));
    result["fur_elise"] = std::make_shared<Song>(prepare(fur_elise()));
    result["jingle_bells"] = std::make_shared<Song>(prepare(jingle_bells()));
    result["ninth_symphony"] = std::make_shared<Song>(prepare(ninth_symphony()));
    return result;
}
