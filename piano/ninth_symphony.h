/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <sstream>
#include <string>
#include <utility>
#include <vector>
#include "song.h"

namespace ninth
{
/**
 * Reads notes as "F#5:1.5 E5 R:2", i.e., the F sharp of the fifth octave during 1.5 beats, an E of half a beat, and a rest of two beats.
 * C4 is the middle C. The | only separate the bars.
 */
inline std::vector<Note> read(const std::string& text)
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

// The chorus, bars 543 to 574: "Freude, schöner Götterfunken...". Beethoven repeats the last 16 bars
constexpr const char* SOPRANOS =
    "F#5:1.5 F#5:1.5 | G5:1.5 A5:1.5 | A5:1.5 G5:1.5 | F#5:1.5 E5:1.5 | D5:1.5 D5:1.5 | E5:1.5 F#5:1.5 | F#5:2.5 E5 | E5:1 R:2 | "
    "F#5:1.5 F#5:1.5 | G5:1.5 A5:1.5 | A5:1.5 G5:1.5 | F#5:1.5 E5:1.5 | D5:1.5 D5:1.5 | E5:1.5 F#5:1.5 | E5:2.5 D5 | D5:1 R:2 | "
    "E5:1.5 E5:1.5 | F#5:1.5 D5:1.5 | E5:1.5 F#5:1 G5 | F#5:1.5 D5:1.5 | E5:1.5 F#5:1 G5 | F#5:1.5 E5:1.5 | D5:1.5 E5:1.5 | A4:1.5 F#5:3 | "
    "F#5:1.5 | G5:1.5 A5:1.5 | A5:1.5 G5:1.5 | F#5:1.5 G5:1 E5 | D5:1.5 D5:1.5 | E5:1.5 F#5:1.5 | E5:2.5 D5 | D5:1.5 R:1.5";
constexpr const char* ALTOS =
    "A4:1.5 A4:1.5 | A4:1.5 A4:1.5 | A4:1.5 A4:1.5 | A4:1.5 A4:1 G4 | F#4:1.5 A4:1.5 | A4:1.5 A4:1.5 | A4:2.5 A4 | A4:1 R:2 | "
    "A4:1.5 A4:1.5 | B4:1.5 C5:1.5 | C5:1.5 B4:1.5 | A4:1.5 G4:1.5 | F#4:1.5 F#4:1.5 | G4:1.5 F#4:1.5 | G4:2.5 F#4 | F#4:1 R:2 | "
    "E4:1.5 A4:1.5 | A4:1.5 A4:1.5 | A4:1.5 A4:1.5 | A4:1.5 A4:1.5 | A4:1.5 F#4:1 E4 | C#5:1.5 C#5:1.5 | F#4:1.5 G#4:1.5 | A4:1.5 A4:3 | "
    "A4:1.5 | B4:1.5 C5:1.5 | C5:1.5 B4:1.5 | A4:1.5 G4:1 B4 | F#4:1.5 F#4:1.5 | G4:1.5 A4:1.5 | G4:2.5 F#4 | F#4:1.5 R:1.5";
constexpr const char* TENORS =
    "D4:1.5 D4:1.5 | E4:1.5 F#4:1.5 | F#4:1.5 E4:1.5 | D4:1.5 D4:1 E4 | F#4:1.5 F#4:1.5 | A3:1.5 D4:1.5 | D4:2.5 C#4 | C#4:1 R:2 | "
    "D4:1.5 D4:1.5 | D4:1.5 D4:1.5 | D4:1.5 D4:1.5 | D4:1.5 D4:1.5 | D4:1.5 D4:1.5 | C#4:1.5 D4:1.5 | C#4:2.5 D4 | D4:1 R:2 | "
    "C#4:1.5 C#4:1.5 | D4:1.5 F#4:1.5 | C#4:1.5 D4:1 E4 | D4:1.5 F#4:1.5 | C#4:1.5 D4:1 E4 | C#4:1.5 A#3:1.5 | B3:1.5 B3:1.5 | C#4:1.5 D4:3 | "
    "D4:1.5 | D4:1.5 E4:1 F#4 | G4:1.5 G4:1.5 | D4:1.5 B3:1 G3 | A3:1.5 D4:1.5 | D4:1.5 D4:1.5 | C#4:2.5 D4 | D4:1.5 R:1.5";

// The strings of the same bars, which never stop. The double basses play an octave below the cellos
constexpr const char* CELLOS =
    "D3 D4 C#4 B3 A3 G3 | F#3 E3 D3 C#3 B2 A3 | A2 A3 B3 C#4 D4 E4 | F#4 G3 A3 B3 A3 C#4 | "
    "D4 A3 G3 F#3 E3 D3 | C#3 D3 B2 A2 B2 G#2 | A2 A3 B3 C#4 D4 E4 | F#4 G4 A3 B3 A3 C#4 | "
    "D4 B3 A3 G3 F#3 E3 | D3 E3 D3 C3 B2 A2 | G2 A3 B3 C4 D4 E4 | F#4 G4 A3 B3 G2 G2 | "
    "A2 G4 F#4 E4 D4 C#4 | B3 A3 D4 A3 F#3 D3 | B2 A2 G#2 A2 A3 A3 | D3 A3 G#3 A3 F#3 D3 | "
    "A2 A3 G#3 A3 E3 C#3 | A2 A3 G#3 A3 F#3 D3 | A2 A3 B3 A3 A2 A2 | A2 A3 G#3 A3 F#3 D3 | "
    "A2 A3 B3 A3 A2 A2 | A#2 A#3 A#3 F#2 F#3 F#3 | B2 B3 B3 E2 E3 E3 | A2 A3 A3 A2 A3 A3 | "
    "D3 D4 C4 B3 A3 G3 | F#3 E3 D3 C3 B2 A2 | G2 A3 B3 C4 D4 E4 | F#4 G4 A3 B3 G2 G2 | "
    "A2 G4 F#4 E4 D4 C#4 | B3 A3 D4 A3 F#3 D3 | B2 A2 G#2 A2 A3 A3 | D3 D4 C#4 D4 F#3 A3";
constexpr const char* VIOLINS =  // only the last 16 bars
    "A4 A5 G#5 A5 E5 C#5 | A4 A5 G#5 A5 F#5 D5 | A4 A5 B5 A5 A4 A4 | A4 A5 G#5 A5 F#5 D5 | "
    "A4 A5 B5 A5 A4 A4 | A#3 A#4 A#4 F#4 F#5 F#5 | B3 B4 B4 E4 E5 E5 | A4 A5 A5 A3 A4 A4 | "
    "D4 D6 C6 B5 A5 G5 | F#5 E5 D5 C5 B4 A4 | G3 A4 B4 C5 D5 E5 | F#5 G5 A5 B5 G4 G4 | "
    "A3 G5 F#5 E5 D5 C#5 | B4 A4 D5 A4 F#4 D4 | B3 A3 G#3 A3 A4 A4 | D4 D5 C#5 D5 F#5 A5";

// What the timpani play in each bar of the chorus: D, A, first D and then A (d), or nothing (.)
constexpr const char* TIMPANI = "DDAAdAAA" "DDDDAAAD" "AAAAA..A" "DDDDAAAD" "AAAAA..A" "DDDDAAAD";
}  // namespace ninth

/**
 * The most famous moment of the last movement of the Symphony No. 9 of Beethoven, in D major. The chorus and the strings
 * are those of the score, and the other instruments are simpler, for a piano with as many hands as needed:
 *
 *   1. the horns alone, which wait and hint at the theme (bars 527 to 542)
 *   2. the whole chorus sings the Ode to Joy, over the strings that run and the timpani that gallop (bars 543 to 590)
 *   3. one bar of this arrangement, to jump to the end of the symphony
 *   4. Maestoso: "Tochter aus Elysium! Freude, schöner Götterfunken!", and the Prestissimo (the last 25 bars)
 */
inline Song ninth_symphony()
{
    constexpr int A0 = 21, D1 = 26, D2 = 38;
    std::vector<Note> notes;
    auto add = [&notes](const int& key, const double& start, const double& beats, const double& strength, const Part& part) {
        if (key >= 21 && key <= 108)  // the keys of the piano
            notes.push_back({key, start, beats, std::clamp(strength, 0.05, 1.0), part});
    };
    auto chord = [&add](const std::vector<int>& keys, const double& start, const double& beats, const double& strength, const Part& part) {
        for (const int& key : keys)
            add(key, start, beats, strength, part);
    };
    // A voice, in some octaves
    auto play = [&add](const std::string& text, const double& start, const std::vector<int>& shifts, const double& strength, const Part& part) {
        for (const Note& note : ninth::read(text))
            for (const int& shift : shifts)
                add(note.key + shift, start + note.start, note.beats, strength, part);
    };

    // 1. The horns, softer and softer. The oboes and the bassoons answer: in B major, in B minor, and then in D major, as the theme
    const std::string horns = "R:1 F#4 F#4:2.5 F#4 ", wait = "F#4:2.5 F#4 F#4:2.5 F#4 F#4:2.5 F#4 F#4:1.5";
    play(horns + "F#4:1.5 F#4:7", 0, {-12, 0}, 0.34, Part::MELODY);
    play("B4:3 C#5:1.5 D#5:1.5", 6, {-12, 0}, 0.3, Part::CHORDS);
    play("D#5:3 E5:1.5 F#5:1.5", 6, {-12, 0}, 0.36, Part::MELODY);
    play("B2:6", 6, {-12, 0, 12}, 0.25, Part::BASS);
    play("F#4 " + wait, 13, {-12, 0}, 0.26, Part::MELODY);
    play("F#4:7", 24, {-12, 0}, 0.22, Part::MELODY);
    play("B4:3 C#5:1.5 D5:1.5", 24, {-12, 0}, 0.24, Part::CHORDS);
    play("D5:3 E5:1.5 F#5:1.5", 24, {-12, 0}, 0.3, Part::MELODY);
    play("B2:6", 24, {-12, 0, 12}, 0.2, Part::BASS);
    play("F#4 " + wait, 31, {-12, 0}, 0.2, Part::MELODY);
    play("D5:3 E5:1.5 F#5:1.5", 42, {-12, 0}, 0.36, Part::CHORDS);
    play("F#5:3 G5:1.5 A5:1.5", 42, {-12, 0}, 0.45, Part::MELODY);
    play("A2:5 B2 C#3", 42, {0, 12}, 0.4, Part::BASS);
    for (int k = 0; k < 12; k++)  // the crescendo
        add(k % 2 == 0 ? A0 + 12 : A0, 42 + 0.5 * k, 0.5, 0.15 + 0.045 * k, Part::BASS);

    // 2. The chorus. Its parts, of 8 bars, and how strong each one is
    constexpr double CHORUS = 48, BAR = 3;
    const std::array<double, 6> strengths = {0.8, 0.86, 0.74, 0.9, 0.8, 1};
    auto sing = [&](const char* text, const std::vector<int>& shifts, const double& strength, const Part& part) {
        for (const Note& note : ninth::read(text))
            for (const double& again : {0.0, 16 * BAR})
            {
                const double beat = note.start + again;
                if (again > 0 && note.start < 16 * BAR)
                    continue;  // only the last 16 bars are repeated
                const double level = strength * strengths[static_cast<std::size_t>(beat / (8 * BAR) + 1e-6)];
                // The chords beat with the trumpets: long, short, long, short
                const double in_bar = std::fmod(beat, BAR);
                const bool is_split = part == Part::CHORDS && in_bar > 1.4 && in_bar < 1.6 && note.beats > 1.4;
                for (const int& shift : shifts)
                {
                    add(note.key + shift, CHORUS + beat, is_split ? 1 : note.beats, level, part);
                    if (is_split)
                        add(note.key + shift, CHORUS + beat + 1, note.beats - 1, 0.85 * level, part);
                }
            }
    };
    sing(ninth::SOPRANOS, {0, 12}, 1, Part::MELODY);
    sing(ninth::ALTOS, {0}, 0.55, Part::CHORDS);
    sing(ninth::TENORS, {0}, 0.55, Part::CHORDS);
    for (const Note& note : ninth::read(ninth::CELLOS))
        for (const double& again : {0.0, 16 * BAR})
        {
            if (again > 0 && note.start < 16 * BAR)
                continue;
            const double beat = note.start + again;
            const bool is_strong = std::fmod(beat, 1.5) < 0.1;
            const double level = (is_strong ? 0.68 : 0.5) * strengths[static_cast<std::size_t>(beat / (8 * BAR) + 1e-6)];
            // The arpeggio of the last bar is the one of bar 590. The first time, the strings go on as in bar 574
            const bool is_last = note.start >= 31 * BAR;
            const std::array<int, 6> first_time = {50, 57, 56, 57, 54, 50};
            const int key = is_last && again == 0 ? first_time[static_cast<std::size_t>(2 * (note.start - 31 * BAR) + 0.1)] : note.key;
            add(key, CHORUS + beat, note.beats, level, Part::BASS);
            add(key - 12, CHORUS + beat, note.beats, level, Part::BASS);
        }
    play(ninth::VIOLINS, CHORUS + 32 * BAR, {12}, 0.45, Part::CHORDS);
    for (const Note& note : ninth::read(ninth::ALTOS))
        if (note.start >= 24 * BAR - 1.6)  // the end, with the altos also an octave higher
            add(note.key + 12, CHORUS + 16 * BAR + note.start, note.beats, 0.5, Part::CHORDS);
    const std::string timpani = ninth::TIMPANI;
    for (std::size_t bar = 0; bar < timpani.size(); bar++)
        if (timpani[bar] != '.')
            for (const auto& [beat, strength] : std::vector<std::pair<double, double>>{{0, 0.8}, {1.5, 0.65}, {2.5, 0.55}})
                add(timpani[bar] == 'D' || (timpani[bar] == 'd' && beat < 1) ? D1 : A0,
                    CHORUS + BAR * static_cast<double>(bar) + beat, 0.5, strength * strengths[bar / 8], Part::BASS);

    // 3. A scale to the end of the symphony
    constexpr double SCALE = CHORUS + 48 * BAR, TOCHTER = SCALE + BAR, MAESTOSO = TOCHTER + 2, PRESTISSIMO = MAESTOSO + 12;
    const std::vector<Note> scale = ninth::read("A4:0.25 B4:0.25 C#5:0.25 D5:0.25 E5:0.25 F#5:0.25 G5:0.25 A5:0.25 B5:0.25 C#6:0.25 D6:0.25 F#6:0.25");
    for (const Note& note : scale)
        for (const int& shift : {-24, -12, 0})
            add(note.key + shift, SCALE + note.start, 0.25, 0.5 + 0.15 * note.start, shift == 0 ? Part::MELODY : Part::CHORDS);
    for (int k = 0; k < 6; k++)
        add(k % 2 == 0 ? D1 : D2, SCALE + 0.5 * k, 0.5, 0.6 + 0.06 * k, Part::BASS);

    // 4. "Tochter aus Elysium!"
    play("G5:3.5 G5 G5:0.75", TOCHTER, {0, 12}, 1, Part::MELODY);
    play("E5:3.5 E5 E5:0.75", TOCHTER, {0, -12}, 0.6, Part::CHORDS);
    play("C#5:3.5 C#5 C#5:0.75", TOCHTER, {0}, 0.6, Part::CHORDS);
    play("A2:3.5 A2 A2:0.75", TOCHTER, {-24, -12, 0}, 0.8, Part::BASS);
    play("E5:0.25 D5:0.75 C#5:0.25 C#5:1", MAESTOSO + 2.75, {0}, 0.4, Part::MELODY);
    play("G4:0.25 G4:0.75 G4:0.25 G4:1", MAESTOSO + 2.75, {0}, 0.25, Part::CHORDS);
    play("E4:0.25 E4:0.75 E4:0.25 E4:1", MAESTOSO + 2.75, {0}, 0.25, Part::CHORDS);
    play("A3:0.25 A3:0.75 A3:0.25 A3:1", MAESTOSO + 2.75, {0, -12}, 0.3, Part::BASS);
    // "Freude, schöner Götterfunken! Götterfunken!", and the strings that fall and climb
    play("F#5:0.75 F#5:0.25 G5:1.5 E5 A5:0.75 A5:0.25 A5 D5 A5:0.75 A5:0.25", MAESTOSO + 6, {0, 12}, 0.95, Part::MELODY);
    play("F#4:0.75 D5:0.25 B4:1.5 C#5 A4:0.75 A4:0.25 A4 D4 A4:0.75 A4:0.25", MAESTOSO + 6, {0}, 0.6, Part::CHORDS);
    play("D4:0.75 D4:0.25 D4:1.5 C#4", MAESTOSO + 6, {0}, 0.6, Part::CHORDS);
    play("D2:0.75 D2:0.25 G2:1.5 A2 A2:0.75 A2:0.25 A2 D2 A2:0.75 A2:0.25", MAESTOSO + 6, {0, -12}, 0.85, Part::BASS);
    auto run = [&](const std::string& names, const double& from, const int& shift, const double& before, const double& after, const Part& part) {
        std::vector<Note> run_notes = ninth::read(names);
        for (std::size_t i = 0; i < run_notes.size(); i++)
        {
            const double progress = static_cast<double>(i) / static_cast<double>(run_notes.size());
            add(run_notes[i].key + shift, from + 0.125 * static_cast<double>(i), 0.125, before + (after - before) * progress, part);
        }
    };
    add(88, MAESTOSO + 4, 1, 0.35, Part::CHORDS);
    add(67, MAESTOSO + 4, 1, 0.3, Part::BASS);
    run("E6 D6 C#6 B5 A5 G5 F#5 E5", MAESTOSO + 5, 0, 0.4, 0.6, Part::CHORDS);
    run("G4 F#4 E4 D4 C#4 B3 A3 G3", MAESTOSO + 5, 0, 0.35, 0.55, Part::BASS);
    run("F#5 E5 D5 C#5 B4 A4 G4 F#4 B5 A5 G5 F#5 E5 D5 C#5 B4 G5 F#5 E5 D5 C#5 B4 A4 G5 "
        "G5 F#5 G5 A5 B5 A5 B5 C#6 D6 C#6 D6 E6 F#6 E6 F#6 D6 C#6 D6 E6 A5 B5 A5 B5 C#6", MAESTOSO + 6, 12, 0.45, 0.75, Part::CHORDS);
    run("D4 C#4 B3 A3 G3 F#3 E3 D3 G4 F#4 E4 D4 C#4 B3 A3 G3 E4 D4 C#4 B3 A3 G3 F#3 E4 "
        "E4 D4 E4 F#4 G4 F#4 G4 E4 F#4 E4 F#4 G4 A4 G4 A4 F#4 E4 F#4 G4 C#4 D4 C#4 D4 E4", MAESTOSO + 6, 0, 0.45, 0.65, Part::BASS);

    // Prestissimo. The piccolo has the theme, twice as fast
    play("A6:1 F#6:1 G6:1 A6:1 | A6:1 G6:1 F#6:1 F#6 E6 | F#6:1 F#6:1 G6:1 A6:1 | A6:1 G6:1 F#6:1 F#6 E6 | "
         "F#6:1 E6:1 F#6:1 C#6:1 | D6:1 C#6:1 D6:1 E6:1 | F#6:1 E6:1 F#6:1 G6:1 | G6:1 F#6:1 G6:1 A6:1", PRESTISSIMO, {0, 12}, 0.85, Part::MELODY);
    // Who repeats a key plays it an octave below the second time, as the pianists do to be this fast
    auto broken = [&](const std::string& text, const double& from, const double& strength, const Part& part) {
        int before = -1;
        for (const Note& note : ninth::read(text))
        {
            const bool is_again = note.key == before;
            add(is_again ? note.key - 12 : note.key, from + note.start, 0.5, is_again ? 0.8 * strength : strength, part);
            before = is_again ? -1 : note.key;
        }
    };
    const std::string first = "F#5 F#5 G5 A5 A5 G5 F#5 E5 ", second = "D5 D5 E5 F#5 F#5 E5 D5 C#5 ", low = "D3 D3 D3 D3 D3 D3 A2 A2 ";
    broken("D6 F#5 G5 A5 A5 G5 F#5 E5 " + first + first + first + "F#5 F#5 E5 E5 F#5 F#5 C#5 C#5 D5 D5 C#5 C#5 D5 D5 E5 E5 "
           "F#5 F#5 E5 E5 F#5 F#5 G5 G5 G5 G5 F#5 F#5 G5 G5 A5 A5", PRESTISSIMO, 0.55, Part::CHORDS);
    broken("F#5 D5 E5 F#5 F#5 E5 D5 C#5 " + second + second + second, PRESTISSIMO, 0.45, Part::CHORDS);
    broken(low + low + low + low + "D3 D3 A2 A2 D3 D3 A2 A2 D3 D3 A2 A2 D3 D3 A2 A2 D3 D3 A2 A2 D3 D3 A2 A2 D3 D3 D3 D3 D3 D3 D3 D3",
           PRESTISSIMO, 0.65, Part::BASS);
    for (int bar = 0; bar < 8; bar++)
        add(D1, PRESTISSIMO + 4 * bar, 1, 0.95, Part::BASS);  // the bass drum

    // From the highest keys to the lowest ones, eight bars. In the last four, twice as fast
    constexpr double HAMMERS = PRESTISSIMO + 32, CLIMB = HAMMERS + 32;
    for (int k = 0; k < 16; k++)
    {
        const double at = HAMMERS + 2 * k;
        const bool is_fast = k >= 8;
        const double length = is_fast ? 0.5 : 1, strength = 0.75 + 0.015 * k;
        chord({93, 102, 105}, at, length, strength, Part::MELODY);
        chord({78, 81, 86, 90}, at, length, 0.6, Part::CHORDS);
        chord({62, 66, 69, 74}, at + 1, 0.5, 0.65, Part::CHORDS);
        chord({D2, D2 + 12}, at, length, strength, Part::BASS);
        chord({D1, D2 - 5}, at + 1, 0.5, strength, Part::BASS);
        if (is_fast)
        {
            chord({81, 90, 93}, at + 0.5, 0.5, 0.65, Part::MELODY);
            chord({50, 54, 57}, at + 1.5, 0.5, 0.55, Part::CHORDS);
            add(D1, at + 0.5, 0.5, 0.7, Part::BASS);
            add(D2, at + 1.5, 0.5, 0.7, Part::BASS);
        }
    }

    // The last scale, in triplets, and the last chords
    constexpr double THIRD = 2.0 / 3.0, LAST_CHORDS = CLIMB + 12, LAST = LAST_CHORDS + 4, END = LAST + 11;
    const std::vector<Note> climb = ninth::read("A5 B5 C#6 D6 E6 F#6 | G6 F#6 G6 A6 B6 C#7 | D7 C#7 D7 E7 F#7 G7");
    for (std::size_t i = 0; i < climb.size(); i++)
    {
        const double at = CLIMB + THIRD * static_cast<double>(i), strength = 0.6 + 0.022 * static_cast<double>(i);
        add(climb[i].key, at, THIRD, strength, Part::MELODY);
        for (const int& shift : {-12, -24})
            add(climb[i].key + shift, at, THIRD, 0.8 * strength, Part::CHORDS);
        add(i % 2 == 0 ? D2 : D1, at, THIRD, 0.8 * strength, Part::BASS);
    }
    for (int k = 0; k < 4; k++)
    {
        chord({93, 98, 102, 105}, LAST_CHORDS + k, 1, 0.9, Part::MELODY);
        chord({62, 66, 69, 74, 78, 81}, LAST_CHORDS + k, 1, 0.6, Part::CHORDS);
        chord({D1, D2, 45, 50}, LAST_CHORDS + k, 1, 0.85, Part::BASS);
    }
    chord({86, 90, 93, 98}, LAST, 10, 1, Part::MELODY);
    chord({57, 62, 66, 69, 74, 78, 81}, LAST, 10, 0.75, Part::CHORDS);
    chord({D1, D2, 45, 50}, LAST, 10, 1, Part::BASS);

    // A key that the melody holds is not played again by the others
    std::vector<Note> melody;
    std::copy_if(notes.begin(), notes.end(), std::back_inserter(melody), [](const Note& note) { return note.part == Part::MELODY; });
    notes.erase(std::remove_if(notes.begin(), notes.end(), [&melody](const Note& note) {
        return note.part != Part::MELODY && std::any_of(melody.begin(), melody.end(), [&note](const Note& held) {
            return held.key == note.key && note.start > held.start - 0.01 && note.start < held.start + held.beats - 0.01;
        });
    }), notes.end());

    // The speeds: those that Beethoven wrote are 84 dotted quarters, 60 quarters in the Maestoso, and then as fast as possible
    const std::vector<std::pair<double, double>> speeds = {
        {0, 1}, {CHORUS, 1}, {CHORUS + 0.01, 1.04}, {SCALE, 1.06}, {SCALE + 1.5, 1}, {TOCHTER, 0.75}, {TOCHTER + 0.01, 0.5}, {PRESTISSIMO - 1, 0.5},
        {PRESTISSIMO, 0.46}, {PRESTISSIMO + 0.01, 1.85}, {CLIMB, 2}, {LAST_CHORDS, 1.9}, {LAST, 1.6}, {LAST + 0.01, 1}, {END, 1}};
    Song song;
    song.credits = "Finale of the Symphony No. 9, by Ludwig van Beethoven (1824). Arrangement by Claude";
    song.tempo = 126;
    for (Note note : without_overlaps(notes))
    {
        const double from = played(note.start, speeds), to = played(note.start + note.beats, speeds);
        note.start = from;
        note.beats = to - from;
        song.notes.push_back(note);
    }

    // The pedal: with each harmony of the horns, only with the strong beats of the chorus, whose strings have to be clear, and with the chords
    song.pedal_from = NO_PEDAL;
    auto pedal = [&](const double& from, const double& to) { song.pedals.emplace_back(played(from + 0.1, speeds), played(to, speeds)); };
    for (const auto& [from, to] : std::vector<std::pair<double, double>>{{1, 6}, {6, 9}, {9, 13}, {13, 24}, {24, 27}, {27, 31}, {31, 42}, {42, 45}, {45, 46.5}})
        pedal(from, to);
    for (double beat = CHORUS; beat < SCALE - 0.1; beat += 1.5)
        pedal(beat, beat + 0.95);
    pedal(TOCHTER, MAESTOSO + 2.7);
    pedal(MAESTOSO + 4, MAESTOSO + 5);
    for (double beat = MAESTOSO + 6; beat < PRESTISSIMO - 0.1; beat += 1)
        pedal(beat, beat + 0.7);
    for (double beat = PRESTISSIMO; beat < HAMMERS - 0.1; beat += 1)
        pedal(beat, beat + 0.9);
    for (double beat = HAMMERS; beat < CLIMB - 0.1; beat += 4)
        pedal(beat, beat + 4);
    pedal(LAST_CHORDS, LAST);
    pedal(LAST, END - 0.5);

    song.beats = played(END, speeds);
    song.signatures = {{0, 2}};
    song.bars = {{0, 3}, {TOCHTER, 2}, {MAESTOSO, 3}, {PRESTISSIMO, 4}};
    song.groups = {{0, 1.5}, {TOCHTER, 1}};
    for (double beat = 0; beat <= END; beat += 0.25)
        song.score_beats.emplace_back(played(beat, speeds), beat);
    return song;
}
