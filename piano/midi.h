/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// Reads a song from a MIDI file (.mid). Such a file has tracks, each one with events: a key goes down or up, the pedal, the tempo...
// It comes from anywhere, so nothing of what it says is trusted: a wrong file gives an error, and never a crash.

#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
#include "song.h"

namespace midi
{
constexpr double TEMPO = 110;             // the times are changed to beats of this tempo, since that of the file can change
constexpr double SHORTEST = 0.08;         // s, so that the key has the time to go down
constexpr double SAME = 0.03;             // s: the same key twice in less than this is only one note
constexpr double PEDAL_UP = 0.06;         // s, at least, so that the notes end
constexpr std::size_t LARGEST = 10000000;  // bytes

/// The bytes of the file, or of one of its tracks
class Bytes
{
public:
    Bytes(const std::uint8_t* begin, const std::uint8_t* end) : at_(begin), end_(end) {}

    std::size_t left() const { return static_cast<std::size_t>(end_ - at_); }

    std::uint8_t peek() const
    {
        if (at_ == end_)
            throw std::runtime_error("it ends too early");
        return *at_;
    }

    std::uint8_t byte()
    {
        const std::uint8_t value = peek();
        at_++;
        return value;
    }

    std::uint32_t number(const int& bytes)
    {
        std::uint32_t value = 0;
        for (int i = 0; i < bytes; i++)
            value = value << 8 | byte();
        return value;
    }

    /// A number of 1 to 4 bytes, with 7 bits in each one. All but the last one have the other bit
    std::uint32_t variable_number()
    {
        std::uint32_t value = 0;
        for (int i = 0; i < 4; i++)
        {
            const std::uint8_t b = byte();
            value = value << 7 | (b & 0x7F);
            if (!(b & 0x80))
                return value;
        }
        throw std::runtime_error("it has a wrong number");
    }

    Bytes part(const std::size_t& size)
    {
        if (size > left())
            throw std::runtime_error("it ends too early");
        at_ += size;
        return {at_ - size, at_};
    }

private:
    const std::uint8_t* at_;
    const std::uint8_t* end_;
};

struct Event
{
    enum class TYPE
    {
        TEMPO,
        SIGNATURE,
        BAR,
        KEY_UP,
        PEDAL,
        KEY_DOWN
    };
    std::uint64_t tick;
    TYPE type;
    std::size_t track;
    int channel;
    int key;    // or 0
    int value;  // the strength of the key (1 to 127), whether the pedal is down, the microseconds of a beat, its sharps, or the
                // 32nd parts of a bar
};

/// The events of a track, added to those of the others
inline void read_track(Bytes track, const std::size_t& index, std::vector<Event>& events)
{
    using TYPE = Event::TYPE;
    std::uint64_t tick = 0;
    int status = 0;
    while (track.left() > 0)
    {
        tick += track.variable_number();
        if (track.peek() & 0x80)
            status = track.byte();
        else if (status < 0x80 || status >= 0xF0)  // without it, it is the one of the previous event
            throw std::runtime_error("it has an unknown event");

        if (status == 0xFF)
        {
            const int type = track.byte();
            Bytes data = track.part(track.variable_number());
            if (type == 0x2F)  // the end of the track
                return;
            if (type == 0x51 && data.left() == 3)
                events.push_back({tick, TYPE::TEMPO, index, 0, 0, static_cast<int>(data.number(3))});
            else if (type == 0x59 && data.left() == 2)
                events.push_back({tick, TYPE::SIGNATURE, index, 0, 0, std::clamp<int>(static_cast<std::int8_t>(data.byte()), -7, 7)});
            else if (type == 0x58 && data.left() == 4)
            {
                const int count = data.byte(), power = data.byte();  // 6 and 3: 6/8
                if (count > 0 && power <= 5)
                    events.push_back({tick, TYPE::BAR, index, 0, 0, count * (32 >> power)});
            }
            continue;
        }
        if (status == 0xF0 || status == 0xF7)
        {
            track.part(track.variable_number());
            continue;
        }
        if (status > 0xF0)
            throw std::runtime_error("it has an unknown event");

        const int type = status & 0xF0, channel = status & 0x0F;
        const int first = track.byte() & 0x7F, second = type == 0xC0 || type == 0xD0 ? 0 : track.byte() & 0x7F;
        if (channel == 9)  // the drums: its keys are not notes
            continue;
        if (type == 0x90 && second > 0)
            events.push_back({tick, TYPE::KEY_DOWN, index, channel, first, second});
        else if (type == 0x80 || type == 0x90)
            events.push_back({tick, TYPE::KEY_UP, index, channel, first, 0});
        else if (type == 0xB0 && first == 64)
            events.push_back({tick, TYPE::PEDAL, index, channel, 0, second >= 64});
    }
}

/// Who plays each note: the highest track is the melody, the lowest one is the bass, and the others are the chords. If there is only
/// one, the hands are at both sides of the middle C
inline void set_parts(std::vector<Note>& notes, const std::vector<std::pair<std::size_t, int>>& tracks)
{
    std::map<std::pair<std::size_t, int>, std::pair<double, int>> sums;  // the sum of the keys of each one, and how many
    for (std::size_t i = 0; i < notes.size(); i++)
    {
        auto& [sum, count] = sums[tracks[i]];
        sum += notes[i].key;
        count++;
    }
    auto height = [&sums](const std::pair<std::size_t, int>& track) {
        const auto& [sum, count] = sums.at(track);
        return sum / count;
    };
    auto highest = sums.begin()->first, lowest = highest;
    for (const auto& [track, sum] : sums)
    {
        if (height(track) > height(highest))
            highest = track;
        if (height(track) <= height(lowest))
            lowest = track;
    }
    for (std::size_t i = 0; i < notes.size(); i++)
    {
        if (sums.size() == 1)
            notes[i].part = notes[i].key < 60 ? Part::BASS : Part::MELODY;
        else
            notes[i].part = tracks[i] == highest ? Part::MELODY : tracks[i] == lowest ? Part::BASS : Part::CHORDS;
    }
}

/// A piano has only one key for each note, but two tracks can play it at the same time. So a note ends when the same key is struck
/// again. The notes must be in order, in seconds
inline std::vector<Note> one_piano(const std::vector<Note>& notes)
{
    std::vector<Note> result;
    std::map<int, std::size_t> last;  // of each key
    for (const Note& note : notes)
    {
        const auto previous = last.find(note.key);
        if (previous != last.end())
        {
            Note& before = result[previous->second];
            if (note.start - before.start < SAME)
            {
                before.beats = std::max(before.beats, note.start + note.beats - before.start);
                before.strength = std::max(before.strength, note.strength);
                continue;
            }
            before.beats = std::min(before.beats, note.start - before.start);
        }
        last[note.key] = result.size();
        result.push_back(note);
    }
    return result;
}

/**
 * @brief Read a song from the content of a MIDI file
 * @throws std::runtime_error If it is not valid or it has no notes
 */
inline Song read(const std::vector<std::uint8_t>& content)
{
    using TYPE = Event::TYPE;
    Bytes file(content.data(), content.data() + content.size());
    if (file.left() < 14 || file.number(4) != 0x4D546864)  // MThd
        throw std::runtime_error("it is not a MIDI file");
    Bytes header = file.part(file.number(4));
    const std::uint32_t format = header.number(2);
    header.number(2);  // the number of tracks, which the file shows anyway
    const std::uint32_t division = header.number(2);
    if (format > 1)
        throw std::runtime_error("it has several songs (format 2), which are not supported");
    // The ticks of a beat, or, if its first bit is 1, the frames of a second (negative) and the ticks of a frame
    const bool has_frames = division & 0x8000;
    const double ticks = has_frames ? (256 - (division >> 8)) * (division & 0xFF) : division;
    if (ticks <= 0)
        throw std::runtime_error("it does not say its speed");

    std::vector<Event> events;
    for (std::size_t track = 0; file.left() >= 8; track++)
    {
        const std::uint32_t name = file.number(4);
        const std::size_t size = std::min<std::size_t>(file.number(4), file.left());  // many programs read those that are cut
        const Bytes data = file.part(size);
        if (name == 0x4D54726B)  // MTrk
            read_track(data, track, events);
    }
    // The other events of the same time keep their order
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) {
        return std::pair(a.tick, a.type != TYPE::TEMPO) < std::pair(b.tick, b.type != TYPE::TEMPO);
    });

    struct Down
    {
        double start;
        int strength;
    };
    std::map<std::pair<std::pair<std::size_t, int>, int>, std::vector<Down>> down;  // the keys of each track and channel
    std::vector<Note> notes;
    std::vector<std::pair<std::size_t, int>> tracks;  // of each note
    std::map<int, bool> pedals;                       // of each channel
    std::vector<std::pair<double, double>> pedal;     // when it is down
    bool is_pedal_down = false;
    double time = 0, second_per_tick = (has_frames ? 1 : 0.5) / ticks;  // 120 beats per minute, if it does not say it
    std::uint64_t tick = 0;
    Song song;
    auto score_beat = [&]() { return static_cast<double>(tick) / ticks; };
    song.score_beats.emplace_back(0, 0);
    auto end_note = [&](const auto& key, const Down& note) {
        notes.push_back({key.second, note.start, std::max(time - note.start, SHORTEST), note.strength / 127.0, Part::MELODY});
        tracks.push_back(key.first);
    };
    for (const Event& event : events)
    {
        time += static_cast<double>(event.tick - tick) * second_per_tick;
        tick = event.tick;
        const std::pair key(std::pair(event.track, event.channel), event.key);
        if (event.type == TYPE::TEMPO && !has_frames)
        {
            second_per_tick = event.value * 1e-6 / ticks;
            song.score_beats.emplace_back(time, score_beat());
        }
        else if (event.type == TYPE::SIGNATURE)
            song.signatures.emplace_back(score_beat(), event.value);
        else if (event.type == TYPE::BAR)
            song.bars.emplace_back(score_beat(), std::max(event.value / 8.0, 0.5));
        else if (event.type == TYPE::KEY_DOWN)
            down[key].push_back({time, event.value});
        else if (event.type == TYPE::KEY_UP)
        {
            std::vector<Down>& same = down[key];
            if (same.empty())
                continue;
            end_note(key, same.front());  // the first one that went down
            same.erase(same.begin());
        }
        else if (event.type == TYPE::PEDAL)
        {
            pedals[event.channel] = event.value;
            const bool is_down = std::any_of(pedals.begin(), pedals.end(), [](const auto& p) { return p.second; });
            if (is_down && !is_pedal_down)
                pedal.push_back({pedal.empty() ? time : std::max(time, pedal.back().second + PEDAL_UP), 1e9});
            else if (!is_down && is_pedal_down)
                pedal.back().second = std::max(time, pedal.back().first);
            is_pedal_down = is_down;
        }
    }
    for (const auto& [key, same] : down)  // those that nobody ended
        for (const Down& note : same)
            end_note(key, note);
    if (notes.empty())
        throw std::runtime_error("it has no notes");

    set_parts(notes, tracks);
    std::stable_sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.start < b.start; });
    song.notes = one_piano(notes);
    song.tempo = TEMPO;
    song.pedal_from = NO_PEDAL;
    const double first = song.notes.front().start, beats = TEMPO / 60;  // without the silence at the beginning
    for (Note& note : song.notes)
    {
        note.start = (note.start - first) * beats;
        note.beats *= beats;
        song.beats = std::max(song.beats, note.start + note.beats);
    }
    song.beats += 2;
    song.score_beats.emplace_back(time + 1, score_beat() + 1 / (ticks * std::max(second_per_tick, 1e-9)));
    for (auto& [beat, written] : song.score_beats)
        beat = (beat - first) * beats;
    for (const auto& [from, to] : pedal)
        song.pedals.push_back({(from - first) * beats, (to - first) * beats});
    return song;
}

/// The path that somebody wrote or pasted: with quotes, or with ~ for the folder of the user
inline std::filesystem::path path_of(std::string text)
{
    const std::string around = " \t\"'";
    const std::size_t begin = text.find_first_not_of(around);
    if (begin == std::string::npos)
        return {};
    text = text.substr(begin, text.find_last_not_of(around) - begin + 1);
    if (text.compare(0, 2, "~/") == 0)
        if (const char* home = std::getenv("HOME"))
            text = home + text.substr(1);
    return std::filesystem::u8path(text);
}

/// @throws std::runtime_error If it cannot be read
inline Song load(const std::filesystem::path& path)
{
    std::error_code error;
    if (!std::filesystem::is_regular_file(path, error))
        throw std::runtime_error("the file does not exist");
    if (std::filesystem::file_size(path, error) > LARGEST || error)
        throw std::runtime_error("the file is too large");
    std::ifstream file(path, std::ios::binary);
    const std::vector<std::uint8_t> content((std::istreambuf_iterator<char>(file)), std::istreambuf_iterator<char>());
    if (!file)
        throw std::runtime_error("the file cannot be read");
    return read(content);
}
}  // namespace midi
