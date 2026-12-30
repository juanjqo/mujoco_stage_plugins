/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// Writes the score of a song: the lines, the discs, etc. of its notes, and where each one is. It knows nothing about the simulator.
//
// A song says which keys sound and when, so the score is a guess of how a person would write it: it has no rests nor ties

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <map>
#include <utility>
#include <vector>
#include "song.h"

namespace score
{
constexpr double GAP = 0.0115;         // m between two lines of a staff. The sizes of all the others are for it
constexpr double BEAT = 0.11;          // m of a beat
constexpr double HEAD = 0.64 * GAP;    // half of the length of the head of a note
constexpr double LINE = 0.09 * GAP;    // thicknesses
constexpr double STEM = 0.12 * GAP;
constexpr double BEAM = 0.42 * GAP;
constexpr double TOP = 12 * GAP, BOTTOM = -11.5 * GAP;  // of the paper, from the middle between both staves
constexpr double PI = 3.14159265358979;

/// Something that is drawn. x goes along the time and y goes up, in m
struct Ink
{
    enum class SHAPE
    {
        LINE,  // straight, with any angle
        HEAD,  // the oval of a note
        DISC
    };
    SHAPE shape;
    double x, y;         // its middle
    double size;         // half of its length, or its radius
    double thickness;    // of a line
    double angle;        // of a line
    bool is_paper;       // white, to make a hole in what is behind
    int level;           // those of a higher one are in front
    std::size_t note;    // of the song, or NO_NOTE. It takes the color of who plays it
    double left, right;  // where it starts and ends
};
constexpr std::size_t NO_NOTE = std::numeric_limits<std::size_t>::max();

class Pen
{
public:
    std::vector<Ink> ink;

    void line(const double& x1, const double& y1, const double& x2, const double& y2, const double& thickness,
              const std::size_t& note = NO_NOTE)
    {
        if (std::hypot(x2 - x1, y2 - y1) < 1e-4)
            return;
        ink.push_back({Ink::SHAPE::LINE, (x1 + x2) / 2, (y1 + y2) / 2, std::hypot(x2 - x1, y2 - y1) / 2, thickness, std::atan2(y2 - y1, x2 - x1),
                       false, 1, note, std::min(x1, x2), std::max(x1, x2)});
    }

    void head(const double& x, const double& y, const bool& is_hollow, const std::size_t& note)
    {
        ink.push_back({Ink::SHAPE::HEAD, x, y, HEAD, 0, 0, false, 2, note, x - HEAD, x + HEAD});
        if (is_hollow)
            ink.push_back({Ink::SHAPE::HEAD, x, y, 0.62 * HEAD, 0, 0, true, 3, NO_NOTE, x - HEAD, x + HEAD});
    }

    void disc(const double& x, const double& y, const double& radius, const bool& is_paper = false)
    {
        ink.push_back({Ink::SHAPE::DISC, x, y, radius, 0, 0, is_paper, is_paper ? 3 : 2, NO_NOTE, x - radius, x + radius});
    }

    /// A smooth line through these points, in gaps from (x, y)
    void curve(const double& x, const double& y, const std::vector<std::array<double, 2>>& points, const double& thickness)
    {
        auto point = [&points](const std::ptrdiff_t& i) {
            return points[static_cast<std::size_t>(std::clamp<std::ptrdiff_t>(i, 0, static_cast<std::ptrdiff_t>(points.size()) - 1))];
        };
        constexpr int PIECES = 3;
        std::array<double, 2> last = points[0];
        for (std::ptrdiff_t i = 0; i + 1 < static_cast<std::ptrdiff_t>(points.size()); i++)
            for (int k = 1; k <= PIECES; k++)
            {
                const double t = static_cast<double>(k) / PIECES;
                std::array<double, 2> next = {};
                for (std::size_t c = 0; c < 2; c++)  // of Catmull and Rom
                {
                    const double a = point(i - 1)[c], b = point(i)[c], d = point(i + 1)[c], e = point(i + 2)[c];
                    next[c] = 0.5 * (2 * b + (d - a) * t + (2 * a - 5 * b + 4 * d - e) * t * t + (3 * b - a - 3 * d + e) * t * t * t);
                }
                line(x + GAP * last[0], y + GAP * last[1], x + GAP * next[0], y + GAP * next[1], thickness);
                last = next;
            }
    }

    /// @param sharps 1: sharp, 0: natural, -1: flat
    void accidental(const double& x, const double& y, const int& sharps)
    {
        const double g = GAP;
        if (sharps < 0)
        {
            line(x - 0.3 * g, y - 0.5 * g, x - 0.3 * g, y + 1.7 * g, STEM);
            curve(x, y, {{-0.3, 0.3}, {0.1, 0.5}, {0.3, 0.2}, {0.05, -0.2}, {-0.3, -0.5}}, 1.4 * STEM);
            return;
        }
        const double low = sharps == 0 ? 0.4 : 1.2, high = sharps == 0 ? 1.4 : 1.2, side = sharps == 0 ? 0.3 : 0.2, end = sharps == 0 ? 0.3 : 0.5;
        line(x - side * g, y - low * g, x - side * g, y + high * g, STEM);
        line(x + side * g, y - high * g, x + side * g, y + low * g, STEM);
        for (const double& bar : {-0.4, 0.4})
            line(x - end * g, y + (bar - 0.12) * g, x + end * g, y + (bar + 0.12) * g, 0.28 * g);
    }
};

/// The note of a white key, and how many semitones it is moved. The steps are the white keys: 0 is the lowest C of MIDI
struct Spelling
{
    int step;
    int sharps;
};

inline int floor_div(const int& a, const int& b) { return (a >= 0 ? a : a - b + 1) / b; }

/// @param fifths The sharps of the signature, or its flats if it is negative
inline int sharps_of_signature(const int& fifths, const int& step)
{
    constexpr std::array<int, 7> PLACES = {1, 3, 5, 0, 2, 4, 6};  // of C, D, E... in the order of the sharps: F C G D A E B
    const int place = PLACES[static_cast<std::size_t>(((step % 7) + 7) % 7)];
    return floor_div(fifths + 6 - place, 7);
}

/// @param goes_up Whether the melody goes then to the next key: such a note is a sharp, and not a flat
inline Spelling spell(const int& key, const int& fifths, const bool& goes_up)
{
    constexpr std::array<int, 7> STEPS = {3, 0, 4, 1, 5, 2, 6}, SEMITONES = {5, 0, 7, 2, 9, 4, 11};  // of F C G D A E B
    // In the order of the fifths, F is -1 and C is 0. The key can be any of these twelve
    for (int place = fifths - (goes_up ? 2 : 3); place <= fifths + 9; place++)
    {
        const std::size_t letter = static_cast<std::size_t>((((place + 1) % 7) + 7) % 7);
        const int sharps = floor_div(place + 1, 7), white = key - sharps - SEMITONES[letter];
        if (((white % 12) + 12) % 12 == 0)
            return {7 * floor_div(white, 12) + STEPS[letter], sharps};
    }
    return {0, 0};  // it does not happen
}

constexpr int E4 = 37, F5 = 45, G2 = 25, A3 = 33;  // the steps of the outer lines of the staves
constexpr int HIGHEST = 52, LOWEST = 19;           // farther, it is written an octave closer, with an 8
constexpr double ROOM = 1.6 * GAP;                 // for that 8, at both sides of the paper

/// @param is_treble In the upper staff
inline double height(const int& step, const bool& is_treble)
{
    return is_treble ? (2.25 + 0.5 * (step - E4)) * GAP : (-2.25 + 0.5 * (step - A3)) * GAP;
}

/// The two clefs, around x
inline void write_clefs(Pen& pen, const double& x)
{
    const double g_line = height(E4 + 2, true), f_line = height(A3 - 2, false);
    pen.curve(x, g_line, {{0.05, -0.5}, {-0.45, -0.05}, {-0.15, 0.7}, {0.55, 0.75}, {1.0, 0.05}, {0.75, -0.75}, {0.0, -1.05}, {-0.95, -0.7},
                          {-1.3, 0.25}, {-0.95, 1.3}, {-0.1, 2.3}, {0.5, 3.3}, {0.55, 4.3}, {0.2, 4.9}, {-0.2, 4.2}, {-0.2, 3.1}, {0.1, 1.1},
                          {0.4, -1.0}, {0.5, -2.0}, {0.2, -2.7}, {-0.4, -2.65}}, 0.24 * GAP);
    pen.disc(x - 0.4 * GAP, g_line - 2.4 * GAP, 0.36 * GAP);
    pen.curve(x, f_line, {{-0.8, 0.0}, {-0.75, 0.65}, {-0.1, 1.0}, {0.6, 0.75}, {0.85, 0.0}, {0.6, -0.95}, {-0.1, -1.8}, {-1.1, -2.45}}, 0.26 * GAP);
    pen.disc(x - 0.6 * GAP, f_line, 0.38 * GAP);
    for (const double& y : {-0.5, 0.5})
        pen.disc(x + 1.45 * GAP, f_line + y * GAP, 0.19 * GAP);
}

/// The sharps or the flats at the beginning, from x to the right
inline void write_signature(Pen& pen, const double& x, const int& fifths)
{
    constexpr std::array<int, 7> SHARPS = {45, 42, 46, 43, 40, 44, 41}, FLATS = {41, 44, 40, 43, 39, 42, 38};  // in the upper staff
    for (int i = 0; i < std::min(std::abs(fifths), 7); i++)
        for (const bool& is_treble : {true, false})
        {
            const int step = (fifths > 0 ? SHARPS : FLATS)[static_cast<std::size_t>(i)] - (is_treble ? 0 : 14);
            pen.accidental(x + 1.1 * GAP * i, height(step, is_treble), fifths > 0 ? 1 : -1);
        }
}

/// The value at a moment, of a list that says when it changes
template <class Value>
Value value_at(const std::vector<std::pair<double, Value>>& changes, const double& beat, const Value& before)
{
    Value value = changes.empty() ? before : changes.front().second;
    for (const auto& [when, next] : changes)
        if (when <= beat + 1e-6)
            value = next;
    return value;
}

/// The notes of a staff that start together
struct Group
{
    struct Head
    {
        std::size_t note;
        Spelling spelling;
        double beats;      // as it is written
        int step = 0;      // where it is written: closer than its own one, if it has an 8
        double y = 0;
        double shift = 0;  // to the other side of the stem, if it touches the next one
    };
    double beat;
    bool is_treble;
    std::vector<Head> heads;  // from the lowest one

    double x() const { return BEAT * beat; }
    double low() const { return heads.front().y; }
    double high() const { return heads.back().y; }
    int beams() const { return heads[0].beats > 0.8 ? 0 : heads[0].beats > 0.36 ? 1 : heads[0].beats > 0.18 ? 2 : 3; }
};

/// The staff of each note. That of the melody is the upper one, also below its lines. The notes of a chord go to the same one
inline std::vector<bool> find_treble(const std::vector<Note>& notes)
{
    std::vector<bool> result(notes.size());
    for (std::size_t i = 0; i < notes.size(); i++)
    {
        double sum = 0, count = 0;
        bool has_bass = false;  // then the left hand is far from the chord
        auto add = [&](const std::size_t& k) {
            has_bass = has_bass || notes[k].part == Part::BASS;
            if (notes[k].part == notes[i].part)
            {
                sum += notes[k].key;
                count++;
            }
        };
        for (std::size_t k = i; k < notes.size() && notes[k].start - notes[i].start < 0.04; k++)
            add(k);
        for (std::size_t k = i; k-- > 0 && notes[i].start - notes[k].start < 0.04;)
            add(k);
        if (notes[i].part == Part::CHORDS)
            result[i] = sum / count >= (has_bass ? 59 : 63) && notes[i].key >= 55;
        else
            result[i] = notes[i].key >= (notes[i].part == Part::MELODY ? 57 : 65);
    }
    return result;
}

/// How long a note is written, from how long its key is down and when the next one of its staff starts
inline double written_beats(const double& beats, const double& until_next)
{
    if (until_next < 0.6 || (beats > 0.55 * until_next && beats < 1.1 * until_next))  // the short ones are often played shorter
        return beats > 1.5 * until_next ? beats : until_next;
    for (const double& usual : {0.25, 0.5, 0.75, 1.0, 1.5, 2.0, 3.0, 4.0})
        if (beats < 1.05 * usual)
            return usual;
    return 4;
}

inline bool has_dot(const double& beats)
{
    const std::array<double, 3> dotted = {0.75, 1.5, 3};
    return std::any_of(dotted.begin(), dotted.end(), [&beats](const double& d) { return std::abs(beats - d) < 0.06 * d; });
}

/// The stems of some groups, with a beam that joins them if there are several
inline void write_stems(Pen& pen, const std::vector<const Group*>& groups, const double& middle, const int& direction)
{
    double low = groups[0]->low(), high = groups[0]->high();
    for (const Group* group : groups)
    {
        low = std::min(low, group->low());
        high = std::max(high, group->high());
    }
    bool goes_up = direction != 0 ? direction > 0 : (low + high) / 2 < middle;
    if (goes_up ? high + 2.5 * GAP > TOP - ROOM : low - 2.5 * GAP < BOTTOM + ROOM)  // it does not fit
        goes_up = !goes_up;
    const double side = goes_up ? 1 : -1, end = std::clamp(goes_up ? std::max(high + 3.2 * GAP, middle) : std::min(low - 3.2 * GAP, middle),
                                                           BOTTOM + ROOM, TOP - ROOM);
    auto stem_x = [&side](const Group& group) { return group.x() + side * (0.9 * HEAD - STEM / 2); };
    for (const Group* group : groups)
        pen.line(stem_x(*group), goes_up ? group->low() : group->high(), stem_x(*group), end, STEM);
    if (groups.size() == 1)
    {
        for (int i = 0; i < groups[0]->beams(); i++)  // its flags
        {
            const double x = stem_x(*groups[0]), y = end - side * i * 0.8 * GAP;
            pen.line(x, y, x + 0.95 * GAP, y - side * 1.1 * GAP, 0.3 * GAP);
        }
        return;
    }
    for (int i = 0; i < 3; i++)
    {
        const double y = end - side * i * 0.7 * GAP;
        for (std::size_t k = 0; k < groups.size();)
        {
            std::size_t last = k;
            while (last + 1 < groups.size() && groups[k]->beams() > i && groups[last + 1]->beams() > i)
                last++;
            if (groups[k]->beams() > i)
            {
                const double from = stem_x(*groups[k]), to = stem_x(*groups[last]);
                const double alone = k > 0 ? -0.9 * GAP : 0.9 * GAP;  // towards the others
                pen.line(from - (last > k ? STEM / 2 : 0), y, last > k ? to + STEM / 2 : from + alone, y, BEAM);
            }
            k = last + 1;
        }
    }
}

/// The score of a song, in order of where each thing starts
inline std::vector<Ink> write(const Song& song)
{
    Pen pen;
    if (song.notes.empty())
        return {};

    // The notes that start together, in each staff
    std::array<std::vector<Group>, 2> staves;
    std::map<Part, std::size_t> last_of_part;
    const std::vector<bool> treble = find_treble(song.notes);
    std::vector<bool> goes_up(song.notes.size(), false);
    for (std::size_t i = 0; i < song.notes.size(); i++)
    {
        const auto previous = last_of_part.find(song.notes[i].part);
        if (previous != last_of_part.end() && song.notes[i].key == song.notes[previous->second].key + 1)
            goes_up[previous->second] = true;
        last_of_part[song.notes[i].part] = i;
    }
    for (std::size_t i = 0; i < song.notes.size(); i++)
    {
        const Note& note = song.notes[i];
        const double beat = song.written(note.start), beats = song.written(note.start + note.beats) - beat;
        const Spelling spelling = spell(note.key, value_at(song.signatures, beat, 0), goes_up[i]);
        const bool is_treble = treble[i];
        std::vector<Group>& staff = staves[is_treble ? 0 : 1];
        if (staff.empty() || beat - staff.back().beat > 0.04)
            staff.push_back({beat, is_treble, {}});
        staff.back().heads.push_back({i, spelling, beats});
    }

    auto is_chord = [&song](const Group::Head& head) { return song.notes[head.note].part == Part::CHORDS; };
    for (std::vector<Group>& staff : staves)
    {
        double bar = -1e9;                // the beat where this bar starts
        std::map<int, int> accidentals;   // those of this bar, by the step
        double last_octave = -1e9;        // the beat of the last group with an 8
        std::vector<Group> filled, open;  // the short notes and the long ones have their own stems
        for (std::size_t n = 0; n < staff.size(); n++)
        {
            Group& group = staff[n];
            const double until_next = n + 1 < staff.size() ? staff[n + 1].beat - group.beat : 4;
            const auto [count_from, bar_beats] = song.bar_at(group.beat);
            const double this_bar = count_from + bar_beats * std::floor((group.beat - count_from + 0.04) / bar_beats);
            if (this_bar != bar)
                accidentals.clear();
            bar = this_bar;
            const int fifths = value_at(song.signatures, group.beat, 0);

            // Too far from the staff: an octave closer
            std::array<int, 2> shifts = {0, 0};  // of the chords, and of the others: only those that are far
            for (const Group::Head& head : group.heads)
                for (int& shift = shifts[is_chord(head) ? 0 : 1];
                     group.is_treble ? head.spelling.step + 7 * shift > HIGHEST : head.spelling.step + 7 * shift < LOWEST;)
                    shift += group.is_treble ? -1 : 1;
            for (Group::Head& head : group.heads)
                head.step = head.spelling.step + 7 * shifts[is_chord(head) ? 0 : 1];
            if (const int octaves = shifts[1] != 0 ? shifts[1] : shifts[0]; octaves != 0)
            {
                const double y = group.is_treble ? TOP - 0.8 * GAP : BOTTOM + 0.8 * GAP, x = group.x();
                if (group.beat - last_octave > 2.1)
                    for (const double& side : {-1.0, 1.0})
                    {
                        pen.disc(x - 1.3 * GAP, y + side * 0.3 * GAP, 0.36 * GAP);
                        pen.disc(x - 1.3 * GAP, y + side * 0.3 * GAP, 0.17 * GAP, true);
                    }
                for (int i = 0; i < std::abs(octaves); i++)  // two lines: two octaves
                    pen.line(x - 0.6 * GAP, y + 0.4 * GAP * i, x + 0.5 * GAP, y + 0.4 * GAP * i, STEM);
                last_octave = group.beat;
            }

            std::sort(group.heads.begin(), group.heads.end(), [](const Group::Head& a, const Group::Head& b) { return a.step < b.step; });
            const double line_low = height(group.is_treble ? E4 : G2, group.is_treble), line_high = height(group.is_treble ? F5 : A3, group.is_treble);
            int last_step = -100, last_accidental = -100;
            bool was_moved = false;
            double accidental_x = 0;
            for (Group::Head& head : group.heads)
            {
                const int step = head.step;
                head.y = height(step, group.is_treble);
                head.beats = written_beats(head.beats, until_next);
                was_moved = step - last_step <= 1 && !was_moved;
                head.shift = was_moved ? 1.75 * HEAD : 0;
                last_step = step;

                const auto [known, is_new] = accidentals.insert({step, sharps_of_signature(fifths, head.spelling.step)});
                if (known->second != head.spelling.sharps)
                {
                    // Those that would touch are one after the other
                    accidental_x = step - last_accidental < 5 ? accidental_x - 1.2 * GAP : -1.45 * GAP;
                    pen.accidental(group.x() + accidental_x, head.y, std::clamp(head.spelling.sharps, -1, 1));
                    known->second = head.spelling.sharps;
                    last_accidental = step;
                }
                const double x = group.x() + head.shift;
                pen.head(x, head.y, head.beats > 1.8, head.note);
                if (has_dot(head.beats))
                    pen.disc(x + 1.25 * GAP, head.y + (step % 2 == 0 ? 0 : 0.5) * GAP, 0.17 * GAP);
            }
            for (double y = line_low - GAP; y > group.low() - 0.25 * GAP; y -= GAP)
                pen.line(group.x() - 1.7 * HEAD, y, group.x() + 1.7 * HEAD, y, LINE);
            for (double y = line_high + GAP; y < group.high() + 0.25 * GAP; y += GAP)
                pen.line(group.x() - 1.7 * HEAD, y, group.x() + 1.7 * HEAD, y, LINE);

            Group shorter{group.beat, group.is_treble, {}}, longer = shorter;
            for (const Group::Head& head : group.heads)
                if (head.beats < 3.5)  // the longest ones have no stem
                    (head.beats > 1.8 ? longer : shorter).heads.push_back(head);
            // The shortest one gives the beams
            for (Group::Head& head : shorter.heads)
                head.beats = std::min_element(shorter.heads.begin(), shorter.heads.end(),
                                              [](const Group::Head& a, const Group::Head& b) { return a.beats < b.beats; })->beats;
            if (!shorter.heads.empty())
                filled.push_back(shorter);
            if (!longer.heads.empty())
                open.push_back(longer);
        }

        // The stems. With long and short notes at once, each one goes to its side
        if (staff.empty())
            continue;
        const bool is_treble = staff[0].is_treble;
        const double middle = height(is_treble ? 41 : 29, is_treble);
        auto direction_of = [](const Group& group, const std::vector<Group>& others) {
            const auto other = std::lower_bound(others.begin(), others.end(), group.beat - 0.02,
                                                [](const Group& a, const double& beat) { return a.beat < beat; });
            if (other == others.end() || other->beat > group.beat + 0.02)
                return 0;
            return group.low() + group.high() > other->low() + other->high() ? 1 : -1;
        };
        for (const Group& group : open)
            write_stems(pen, {&group}, middle, direction_of(group, filled));
        auto unit_of = [&song](const Group& group) {  // those of the same beat are joined, or of the same bar, if it is short
            const auto [count_from, bar_beats] = song.bar_at(group.beat);
            const double unit = value_at(song.groups, group.beat, bar_beats == 1.5 ? 1.5 : 1.0);
            return std::pair(count_from, std::floor((group.beat - count_from + 0.04) / unit));
        };
        for (std::size_t n = 0; n < filled.size();)
        {
            std::vector<const Group*> joined = {&filled[n]};
            int direction = direction_of(filled[n], open);
            for (n++; n < filled.size() && joined[0]->beams() > 0 && filled[n].beams() > 0 && unit_of(filled[n]) == unit_of(*joined[0]); n++)
            {
                joined.push_back(&filled[n]);
                direction = direction != 0 ? direction : direction_of(filled[n], open);
            }
            write_stems(pen, joined, middle, direction);
        }
    }

    // The lines of the bars, a bit before their first notes
    const double end = song.written(song.beats);
    const double begin = std::min(0.0, song.written(song.notes.front().start));
    for (std::size_t i = 0; i < std::max<std::size_t>(song.bars.size(), 1); i++)
    {
        const auto [from, beats] = song.bars.empty() ? std::pair(0.0, 4.0) : song.bars[i];
        const double to = i + 1 < song.bars.size() ? song.bars[i + 1].first : end + 1e-6;
        for (int k = 0; from + k * beats < to; k++)
            if (const double beat = from + k * beats; beat > begin + 0.1)
                pen.line(BEAT * beat - 1.35 * GAP, height(G2, false), BEAT * beat - 1.35 * GAP, height(F5, true), LINE);
    }

    std::stable_sort(pen.ink.begin(), pen.ink.end(), [](const Ink& a, const Ink& b) { return a.left < b.left; });
    return std::move(pen.ink);
}
}  // namespace score
