/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <iterator>
#include <string>
#include <utility>
#include <vector>
#include "song.h"

namespace jingle
{
constexpr const char* VERSE =  // "Dashing through the snow..."
    "D4:1 B4:1 A4:1 G4:1 | D4:3 D4 D4 | D4:1 B4:1 A4:1 G4:1 | E4:4 | E4:1 C5:1 B4:1 A4:1 | F#4:4 | D5:1 D5:1 C5:1 A4:1 | B4:4 | "
    "D4:1 B4:1 A4:1 G4:1 | D4:4 | D4:1 B4:1 A4:1 G4:1 | E4:3 E4:1 | E4:1 C5:1 B4:1 A4:1 | D5:1 D5:1 D5:1 D5:1 | E5:1 D5:1 C5:1 A4:1 | G4:2 D5:2";
constexpr const char* CHORUS =  // "Jingle bells, jingle bells..."
    "B4:1 B4:1 B4:2 | B4:1 B4:1 B4:2 | B4:1 D5:1 G4:1.5 A4 | B4:4 | C5:1 C5:1 C5:1.5 C5 | C5:1 B4:1 B4:1 B4 B4 | B4:1 A4:1 A4:1 B4:1 | A4:2 D5:2 | "
    "B4:1 B4:1 B4:2 | B4:1 B4:1 B4:2 | B4:1 D5:1 G4:1.5 A4 | B4:4 | C5:1 C5:1 C5:1.5 C5 | C5:1 B4:1 B4:1 B4 B4 | D5:1 D5:1 C5:1 A4:1 | G4:4";
constexpr const char* LAST_LINE = "C5:1 C5:1 C5:1.5 C5 | C5:1 B4:1 B4:1 B4 B4 | D5:1 D5:1 C5:1 A4:1 | G4:4";
constexpr const char* STORM =  // the chorus, in minor
    "A#4:1 A#4:1 A#4:2 | A#4:1 A#4:1 A#4:2 | A#4:1 D5:1 G4:1.5 A4 | A#4:4 | C5:1 C5:1 C5:1.5 C5 | C5:1 A#4:1 A#4:1 A#4 A#4 | "
    "A#4:1 A4:1 A4:1 A#4:1 | A4:2 D5:2";
constexpr const char* SWING =  // the chorus, as a pianist of jazz could play it. Its short notes are not even
    "B5:1 A#5 B5 R B5:1.5 | B5:1 A#5 B5 R D6:1.5 | B5:1 D6:1 G5:1 G#5 A5 | B5:2 D6 B5 G5 E5 | "
    "C6:1 B5 C6 R C6:1 C6 | C6 D6 B5:1 R B5 A5 B5 | A5:1 C#6 A5 E5:1 A5 B5 | A5:1 F#5 A5 D6:1 C6 A5 | "
    "B5:1 A#5 B5 R B5:1.5 | D6 B5 A5 G5 E5 G5 A#5 B5 | B5:1 D6:1 G5:1 G#5 A5 | B5:1 D6 E6 G6:2 | "
    "E6:1 D6 C6 R C6:1 C6 | C6 D6 B5:1 R B5 A#5 B5 | D6 D#6 D6 C6 A5 F#5 D5 F#5 | G5:1 R G5 G6:1 R:1";
constexpr const char* WALK =  // the bass of that part
    "G2:1 B2:1 D3:1 E3:1 | F3:1 E3:1 D3:1 B2:1 | G2:1 A2:1 A#2:1 B2:1 | F3:1 D3:1 B2:1 G2:1 | C3:1 E3:1 G3:1 F#3:1 | G3:1 D3:1 B2:1 G#2:1 | "
    "A2:1 C#3:1 E3:1 G3:1 | F#3:1 D3:1 C3:1 A2:1 | G2:1 B2:1 D3:1 E3:1 | F3:1 D3:1 B2:1 G2:1 | G2:1 A2:1 A#2:1 B2:1 | G3:1 F3:1 D3:1 B2:1 | "
    "C3:1 D3:1 D#3:1 E3:1 | D3:1 B2:1 G2:1 G#2:1 | A2:1 D3:1 F#2:1 D2:1 | G2:1 D2:1 G1:2";

struct Chord
{
    int root;  // 0 is C, 1 is C sharp...
    std::vector<int> intervals;
};

/// The keys of a chord that are between two ones
inline std::vector<int> inside(const Chord& chord, const int& low, const int& high)
{
    std::vector<int> keys;
    for (int key = low; key <= high; key++)
        if (std::any_of(chord.intervals.begin(), chord.intervals.end(), [&](const int& i) { return (key - chord.root - i + 120) % 12 == 0; }))
            keys.push_back(key);
    return keys;
}
}  // namespace jingle

/**
 * Jingle Bells, of James Lord Pierpont (1857), in G major. This arrangement is a ride in the sleigh:
 *
 *   1. a music box plays the first half of the chorus, and the horse starts to trot
 *   2. the verse, with the left hand that jumps between the bass and the chords, as in a ragtime, and snow in the long notes
 *   3. the chorus in octaves, with the bells of the sleigh
 *   4. the chorus again, as jazz: with a swing, and a bass that walks
 *   5. a storm: the chorus in G minor, slow, over large arpeggios, and a climb that leaves it
 *   6. the chorus in A major, with the whole piano
 *   7. the last line twice: the music box, which stops, and then everything
 */
inline Song jingle_bells()
{
    using namespace jingle;
    constexpr double BAR = 4, VERSE_START = 8 * BAR, CHORUS_START = VERSE_START + 16 * BAR, SWING_START = CHORUS_START + 16 * BAR,
                     STORM_START = SWING_START + 16 * BAR, CLIMB = STORM_START + 8 * BAR, FINALE = CLIMB + 2 * BAR, BOX = FINALE + 16 * BAR,
                     LAST_START = BOX + 4 * BAR, SCALE = LAST_START + 3 * BAR, LAST_CHORDS = SCALE + 5, END = LAST_CHORDS + 15;
    constexpr int HIGHER = 2;  // the finale, in semitones: from G to A
    const std::vector<int> major = {0, 4, 7}, minor = {0, 3, 7}, seventh = {0, 4, 7, 10}, sixth = {0, 4, 7, 9}, diminished = {0, 3, 6, 9};
    constexpr int C = 0, C_SHARP = 1, D = 2, E_FLAT = 3, E = 4, G = 7, A = 9, B_FLAT = 10;
    const Chord g = {G, major}, c = {C, major}, a_minor = {A, minor}, a7 = {A, seventh}, d7 = {D, seventh}, g7 = {G, seventh}, g_minor = {G, minor},
                g6 = {G, sixth}, c6 = {C, sixth};
    // One for each bar
    const std::vector<Chord> verse = {g, g, g, c, a_minor, d7, d7, g, g, g, g, c, a_minor, d7, d7, g};
    const std::vector<Chord> chorus = {g, g, g, g7, c, g, a7, d7, g, g, g, g7, c, g, d7, g};
    const std::vector<Chord> swing = {g6, g7, g6, g7, c6, g6, a7, d7, g6, g7, g6, g7, c6, g6, d7, g6};
    const std::vector<Chord> storm = {g_minor, {E_FLAT, major}, g_minor, {B_FLAT, major}, {C, minor}, g_minor, {C_SHARP, diminished}, d7};

    std::vector<Note> notes;
    auto add = [&notes](const int& key, const double& start, const double& beats, const double& strength, const Part& part) {
        if (key >= 21 && key <= 108)  // the keys of the piano
            notes.push_back({key, start, beats, std::clamp(strength, 0.05, 1.0), part});
    };
    // A voice, in some octaves
    auto play = [&add](const std::string& text, const double& start, const std::vector<int>& shifts, const double& strength, const Part& part) {
        for (const Note& note : read_notes(text))
            for (const int& shift : shifts)
                add(note.key + shift, start + note.start, note.beats, strength, part);
    };
    auto higher = [](Chord chord, const int& shift) {
        chord.root = (chord.root + shift) % 12;
        return chord;
    };
    auto low_root = [](const Chord& chord) { return chord.root + (chord.root < 4 ? 36 : 24); };  // from E1 to E flat 2
    // The left hand that jumps: the root, the chord, the fifth, and the chord
    auto stride = [&](const std::vector<Chord>& chords, const double& start, const int& shift, const double& strength, const bool& is_large) {
        for (std::size_t bar = 0; bar < chords.size(); bar++)
        {
            const Chord chord = higher(chords[bar], shift);
            const double at = start + BAR * static_cast<double>(bar);
            const int root = low_root(chord), fifth = root >= 33 ? root - 5 : root + 7;
            for (const auto& [beat, key] : {std::pair(0, root), std::pair(2, fifth)})
            {
                add(key, at + beat, 0.9, strength, Part::BASS);
                add(is_large ? key - 12 : key + 12, at + beat, 0.9, (is_large ? 0.9 : 0.6) * strength, Part::BASS);
            }
            for (const double& beat : {1.0, 3.0})
                for (const int& key : inside(chord, 52, is_large ? 65 : 62))
                    add(key, at + beat, 0.45, 0.6 * strength, Part::CHORDS);
        }
    };
    // The notes of the chord below those of a melody
    auto fill = [&](const std::string& text, const std::vector<Chord>& chords, const double& start, const int& shift, const int& transposition,
                    const double& strength) {
        for (const Note& note : read_notes(text))
        {
            const Chord chord = higher(chords[static_cast<std::size_t>(note.start / BAR + 1e-6)], transposition);
            const int key = note.key + shift;
            if (note.beats > 0.9)
                for (const int& inner : inside(chord, key - 9, key - 3))
                    add(inner, start + note.start, note.beats, strength, Part::CHORDS);
        }
    };

    // 1. The music box, slow and high. In its last two bars, the horse
    for (const Note& note : read_notes(CHORUS))
        if (note.start < VERSE_START)
        {
            add(note.key + 24, note.start, note.beats, 0.42, Part::MELODY);
            if (std::fmod(note.start, 2) < 0.1)
                add(note.key + 36, note.start, 0.5, 0.2, Part::CHORDS);
        }
    for (std::size_t bar = 0; bar < 8; bar++)
    {
        const std::vector<int> keys = inside(chorus[bar], 66, 79);
        const std::array<std::size_t, 8> order = {0, 1, 2, 1, 0, 1, 2, 1};
        for (std::size_t k = 0; k < order.size(); k++)
            add(keys[order[k]], BAR * static_cast<double>(bar) + 0.5 * static_cast<double>(k), 0.5, 0.2, Part::CHORDS);
    }
    for (int beat = 0; beat < 8; beat++)
        for (const int& octave : {0, 12})
            add((beat < 4 ? 33 : 38) + (beat % 2 == 0 ? 0 : 7) + octave, VERSE_START - 8 + beat, 0.45, 0.2 + 0.04 * beat, Part::BASS);

    // 2. The verse
    play(VERSE, VERSE_START, {12}, 0.7, Part::MELODY);
    fill(VERSE, verse, VERSE_START, 12, 0, 0.32);
    stride(verse, VERSE_START, 0, 0.5, false);
    for (const Note& note : read_notes(VERSE))
        if (note.beats > 2.5)  // the snow
        {
            const std::vector<int> keys = inside(verse[static_cast<std::size_t>(note.start / BAR + 1e-6)], note.key + 15, 105);
            for (std::size_t k = 0; k < 6; k++)
                add(keys[k < 4 ? k : 6 - k], VERSE_START + note.start + 1 + 0.5 * static_cast<double>(k), 0.5, 0.36, Part::CHORDS);
        }

    // 3. The chorus. The bells sound between the beats
    play(CHORUS, CHORUS_START, {0, 12}, 0.85, Part::MELODY);
    fill(CHORUS, chorus, CHORUS_START, 12, 0, 0.4);
    stride(chorus, CHORUS_START, 0, 0.62, true);
    for (int k = 0; k < 64; k++)
    {
        const std::vector<int> bells = inside(chorus[static_cast<std::size_t>(k / 4)], 93, 105);
        for (const int& key : k % 2 == 0 ? std::vector<int>{bells[0], bells[2]} : std::vector<int>{bells[1]})
            add(key, CHORUS_START + k + 0.5, 0.4, 0.26, Part::CHORDS);
    }

    // 4. Jazz. The chords do not fall on the beats
    play(SWING, SWING_START, {0}, 0.8, Part::MELODY);
    play(WALK, SWING_START, {0}, 0.62, Part::BASS);
    play(WALK, SWING_START, {-12}, 0.4, Part::BASS);
    for (std::size_t bar = 0; bar < swing.size(); bar++)
        for (const double& beat : bar % 2 == 0 ? std::vector<double>{0, 1.5} : std::vector<double>{0.5, 2.5, 3.5})
            for (const int& key : inside(swing[bar], 57, 68))
                add(key, SWING_START + BAR * static_cast<double>(bar) + beat, 0.4, 0.4, Part::CHORDS);

    // 5. The storm, louder and louder
    auto rage = [&](const double& beat) { return 0.45 + 0.4 * (beat - STORM_START) / (FINALE - STORM_START); };
    for (const Note& note : read_notes(STORM))
        for (const auto& [shift, level] : {std::pair(-12, 0.8), std::pair(0, 1.0), std::pair(12, 0.7)})
            if (shift < 12 || note.start >= 4 * BAR)
                add(note.key + shift, STORM_START + note.start, note.beats, 1.15 * level * rage(STORM_START + note.start), Part::MELODY);
    for (std::size_t bar = 0; bar < storm.size(); bar++)
    {
        const double at = STORM_START + BAR * static_cast<double>(bar);
        const int root = low_root(storm[bar]);
        add(root, at, BAR, rage(at), Part::BASS);
        add(root - 12, at, BAR, rage(at), Part::BASS);
        // Up and down, four notes in each beat
        const std::vector<int> keys = inside(storm[bar], root + 5, 88);
        for (std::size_t k = 1; k < 16; k++)
            add(keys[std::min(k <= 8 ? k : 16 - k, keys.size() - 1)], at + 0.25 * static_cast<double>(k), 0.25, 0.5 * rage(at), Part::BASS);
    }
    // The climb: the seventh of E, the door to A major
    const std::vector<int> stairs = inside({E, seventh}, 40, 100);
    const std::size_t steps = stairs.size() - 3;
    for (std::size_t k = 0; k < 32; k++)
    {
        const std::size_t step = k * steps / 32;
        const double at = CLIMB + 0.25 * static_cast<double>(k), strength = 0.5 + 0.014 * static_cast<double>(k);
        add(stairs[step + (k % 2 == 0 ? 0 : 2)], at, 0.25, strength, k < 16 ? Part::CHORDS : Part::MELODY);
        if (k % 4 == 0)
            for (const int& key : {28, 40})
                add(key, at, 0.9, strength, Part::BASS);
    }

    // 6. The finale
    play(CHORUS, FINALE, {HIGHER, HIGHER + 12}, 1, Part::MELODY);
    fill(CHORUS, chorus, FINALE, HIGHER + 12, HIGHER, 0.55);
    stride(chorus, FINALE, HIGHER, 0.85, true);
    for (std::size_t bar = 0; bar < 16; bar++)
    {
        // All the bells: they fall in a bar and climb in the next one
        std::vector<int> peal = inside(higher(chorus[bar], HIGHER), 86, 106);
        if (bar % 2 == 0)
            std::reverse(peal.begin(), peal.end());
        const std::array<std::size_t, 8> order = {0, 1, 2, 1, 2, 3, 4, 3};
        for (std::size_t k = 0; k < order.size(); k++)
            add(peal[order[k]], FINALE + BAR * static_cast<double>(bar) + 0.5 * static_cast<double>(k), 0.5, 0.42, Part::CHORDS);
    }

    // 7. The music box again, which gets tired before its last note
    for (const Note& note : read_notes(LAST_LINE))
        if (note.start < 3 * BAR - 0.1)
            add(note.key + HIGHER + 24, BOX + note.start, note.beats, 0.4 - 0.015 * note.start, Part::MELODY);
    for (std::size_t bar = 0; bar < 3; bar++)
    {
        const std::vector<int> keys = inside(higher(chorus[12 + bar], HIGHER), 66, 82);
        const std::array<std::size_t, 4> order = {0, 1, 2, 1};
        for (std::size_t k = 0; k < order.size(); k++)
            add(keys[order[k]], BOX + BAR * static_cast<double>(bar) + static_cast<double>(k), 1, 0.2, Part::CHORDS);
    }
    // And everything, broad
    const std::vector<Chord> last = {{D, major}, {A, major}, {E, seventh}};
    for (const Note& note : read_notes(LAST_LINE))
        if (note.start < 3 * BAR - 0.1)
            for (const int& shift : {0, 12, 24})
                add(note.key + HIGHER + shift, LAST_START + note.start, note.beats, shift == 24 ? 0.7 : 1, Part::MELODY);
    for (std::size_t bar = 0; bar < last.size(); bar++)
        for (int half = 0; half < 2; half++)
        {
            const double at = LAST_START + BAR * static_cast<double>(bar) + 2 * half;
            const int root = low_root(last[bar]);
            for (const int& key : {root - 12, root})
                add(half == 0 ? key : key + 7, at, 1.9, 0.95, Part::BASS);
            for (const double& beat : {0.0, 1.0})
                for (const int& key : inside(last[bar], 50, 68))
                    add(key, at + beat, 0.9, 0.6, Part::CHORDS);
        }
    // All the keys of A major, up to the highest one
    const std::vector<int> scale = inside({A, {0, 2, 4, 5, 7, 9, 11}}, 45, 105);
    for (std::size_t k = 0; k < scale.size(); k++)
        add(scale[k], SCALE + 0.125 * static_cast<double>(k), 0.35, 0.5 + 0.012 * static_cast<double>(k),
            scale[k] < 57 ? Part::BASS : scale[k] < 76 ? Part::CHORDS : Part::MELODY);
    for (const int& key : {21, 33})
        add(key, SCALE, 4.5, 1, Part::BASS);
    // The rhythm of "Jingle bells" with the last chord, far away in the bells, and the last note of the horse
    for (const auto& [at, beats] : {std::pair(LAST_CHORDS, 1.0), std::pair(LAST_CHORDS + 1, 1.0), std::pair(LAST_CHORDS + 2, 4.0)})
        for (const int& key : {21, 33, 45, 57, 61, 64, 69, 73, 76, 81, 85, 88, 93})
            add(key, at, beats, key < 40 || key > 80 ? 1 : 0.7, key < 48 ? Part::BASS : key > 80 ? Part::MELODY : Part::CHORDS);
    for (const auto& [at, beats] : {std::pair(LAST_CHORDS + 7, 1.0), std::pair(LAST_CHORDS + 8, 1.0), std::pair(LAST_CHORDS + 9, 2.0)})
        for (const int& key : {97, 105})
            add(key, at, beats, 0.3, Part::MELODY);
    for (const int& key : {21, 33})
        add(key, LAST_CHORDS + 12, 1, 0.9, Part::BASS);

    // A key that the melody holds is not played again by the others
    std::vector<Note> melody;
    std::copy_if(notes.begin(), notes.end(), std::back_inserter(melody), [](const Note& note) { return note.part == Part::MELODY; });
    notes.erase(std::remove_if(notes.begin(), notes.end(), [&melody](const Note& note) {
        return note.part != Part::MELODY && std::any_of(melody.begin(), melody.end(), [&note](const Note& held) {
            return held.key == note.key && note.start > held.start - 0.01 && note.start < held.start + held.beats - 0.01;
        });
    }), notes.end());

    const std::vector<std::pair<double, double>> speeds = {
        {0, 0.55}, {VERSE_START - 8, 0.55}, {VERSE_START, 0.95}, {CHORUS_START, 1}, {SWING_START, 1}, {SWING_START + 0.01, 0.85},
        {STORM_START - 4, 0.85}, {STORM_START, 0.6}, {STORM_START + 0.01, 0.5}, {CLIMB, 0.55}, {FINALE - 2, 0.75}, {FINALE, 0.6}, {FINALE + 0.01, 1.05},
        {BOX - 4, 1.05}, {BOX, 0.7}, {BOX + 0.01, 0.55}, {BOX + 8, 0.5}, {BOX + 11, 0.25}, {LAST_START, 0.25}, {LAST_START + 0.01, 0.72},
        {SCALE - 2, 0.65}, {SCALE, 0.5}, {SCALE + 0.01, 0.8}, {LAST_CHORDS, 0.8}, {END, 0.8}};
    // In the jazz, the second half of each beat comes later
    auto swung = [](const double& beat) {
        if (beat < SWING_START || beat > STORM_START)
            return beat;
        const double whole = std::floor(beat + 1e-9), rest = beat - whole;
        return whole + (rest < 0.5 ? rest * 4 / 3 : 2.0 / 3 + (rest - 0.5) * 2 / 3);
    };
    auto when = [&](const double& beat) { return played(swung(beat), speeds); };

    Song song;
    song.credits = "Jingle Bells, by James Lord Pierpont (1857). Arrangement by Claude";
    song.tempo = 200;
    for (Note note : without_overlaps(notes))
    {
        const double from = when(note.start), to = when(note.start + note.beats);
        note.start = from;
        note.beats = to - from;
        song.notes.push_back(note);
    }

    // The pedal: with each chord, or from each bass to its chord if the left hand jumps. None in the jazz
    song.pedal_from = NO_PEDAL;
    auto pedal = [&](const double& from, const double& to) { song.pedals.emplace_back(when(from + 0.1), when(to)); };
    for (double beat = 0; beat < VERSE_START - 8.1; beat += BAR)
        pedal(beat, beat + BAR);
    for (const auto& [from, to] : {std::pair(VERSE_START, SWING_START), std::pair(FINALE, BOX)})
        for (double beat = from; beat < to - 0.1; beat += 2)
            pedal(beat, beat + 1.5);
    for (double beat = STORM_START; beat < CLIMB - 0.1; beat += BAR)
        pedal(beat, beat + BAR);
    for (double beat = CLIMB; beat < FINALE - 0.1; beat += 1)
        pedal(beat, beat + 1);
    for (double beat = BOX; beat < LAST_START - 4.1; beat += BAR)
        pedal(beat, beat + BAR);
    for (double beat = LAST_START; beat < SCALE - 0.1; beat += 2)
        pedal(beat, beat + 2);
    pedal(SCALE, LAST_CHORDS);
    pedal(LAST_CHORDS, LAST_CHORDS + 6.5);
    pedal(LAST_CHORDS + 7, LAST_CHORDS + 11.5);

    song.beats = when(END);
    song.signatures = {{0, 1}, {STORM_START, -2}, {CLIMB, 3}};
    song.groups = {{0, 2}, {STORM_START, 1}, {FINALE, 2}, {SCALE, 1}};
    for (double beat = 0; beat <= END; beat += 0.25)
        song.score_beats.emplace_back(when(beat), beat);
    return song;
}
