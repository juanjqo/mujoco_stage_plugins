/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

// The sound of the notes, in stereo. It is calculated: there are no recordings. It knows nothing about the simulator nor the speaker.
//
// Each note is a sum of sines (partials) that fade. Those of the piano are made as its strings and its hammers do it, see
// piano_waves(), and then they sound in a room

#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <cstdint>
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace sound
{
constexpr int SAMPLE_RATE = 48000;
constexpr double PI = 3.14159265358979;

struct Partial
{
    double ratio;      // of its frequency to that of the note
    double amplitude;
    double decay;      // per second, for the middle C. Lower notes last longer
};

struct Instrument
{
    std::vector<Partial> partials;  // empty: those of piano_waves()
    double release;                 // decay when the key goes up, per second
};

inline const std::map<std::string, Instrument>& instruments()
{
    static const std::map<std::string, Instrument> INSTRUMENTS = {
        {"piano", {{}, 14}},
        {"simple_piano", {{{1, 1, 1.1}, {2.001, 0.55, 1.5}, {3.004, 0.35, 2.0}, {4.01, 0.2, 2.6}, {5.02, 0.13, 3.3}, {6.035, 0.08, 4.0},
                           {7.05, 0.05, 5.0}, {8.08, 0.03, 6.0}}, 18}},
        {"music_box", {{{1, 1, 2.0}, {2.76, 0.25, 6.0}, {5.4, 0.12, 14.0}}, 4}},
        {"organ", {{{1, 1, 0}, {2, 0.6, 0}, {3, 0.3, 0}, {4, 0.3, 0}, {6, 0.12, 0}, {8, 0.1, 0}}, 40}}};
    return INSTRUMENTS;
}

/// The MIDI number 60 is the middle C, and each one is a semitone
inline double frequency_of(const double& note) { return 440 * std::pow(2, (note - 69) / 12); }

/// A sine that fades
struct Wave
{
    double frequency;    // Hz
    double decay;        // per second
    double left, right;  // its amplitude in each speaker
};

/// Always the same number between -1 and 1 for each note and each i: no two strings of a piano are equal
inline double variation(const int& note, const int& i)
{
    std::uint32_t x = static_cast<std::uint32_t>(note * 1009 + i * 9176 + 12345);
    x = (x ^ (x >> 15)) * 0x2C1B3C6Du;
    x = (x ^ (x >> 12)) * 0x297A2D39u;
    return static_cast<double>(x ^ (x >> 15)) / 2147483648.0 - 1;
}

/**
 * @brief The waves of a note of a piano
 * @param loudness From 0 to 1
 *
 * - The strings are stiff, so the partials are higher than 2, 3, 4... times the frequency of the note.
 * - The hammer hits them at 1/8 of their length, so the partials 8, 16... are weaker. The harder it hits, the more high partials.
 * - The wood does not move much with the lowest frequencies: a low note is heard by its other partials.
 * - A note has two or three strings, which are not equally tuned. At first they move together, and the sound fades fast. Then they do
 *   not, and what remains lasts long. Here each partial has a wave for each of these two parts.
 */
inline std::vector<Wave> piano_waves(const int& note, const double& loudness)
{
    const double octaves = (note - 60) / 12.0;
    const double stiffness = std::exp(0.085 * note - 12.9) + std::exp(-0.085 * note - 6.2);
    const double stretch = 1.6 * octaves * std::abs(octaves);  // cents. As the partials are high, the octaves are tuned a bit wider
    const double first = frequency_of(note + stretch / 100) / std::sqrt(1 + stiffness);
    const double brightness = (400 + 3000 * loudness) * std::pow(2, octaves / 3);  // Hz
    const double side = std::clamp(octaves / 4, -1.0, 1.0) * 0.45;                 // the low notes are at the left
    const double slow = 0.42 * std::pow(2, octaves / 1.35);                        // decay of the first partial
    std::vector<Wave> waves;
    double energy = 0;
    for (int n = 1; n <= 40; n++)
    {
        const double frequency = n * first * std::sqrt(1 + stiffness * n * n);
        if (frequency > 12000)
            break;
        const double wood = frequency * frequency / (frequency * frequency + 85 * 85);
        const double amplitude = (0.6 + 0.4 * std::abs(std::sin(PI * n / 8.0))) / std::pow(n, 0.9) * std::exp(-frequency / brightness) * wood *
                                 (1 + 0.25 * variation(note, n));
        if (n > 1 && amplitude < 1e-4 * std::sqrt(energy))
            continue;
        energy += amplitude * amplitude;
        // The high frequencies fade before
        const double decay = slow * (1 + 0.16 * (n - 1)) + 0.9 * std::pow(frequency / 2500, 2) * (note < 84 ? 1 : 0.35);
        const double cents = 0.45 + 0.35 * variation(note, 100 + n);
        const double rest = 0.24 + 0.08 * variation(note, 200 + n);  // of the amplitude, in the second part
        auto add = [&](const double& f, const double& d, const double& a, const double& pan) {
            const double angle = (std::clamp(pan, -1.0, 1.0) + 1) * PI / 4;
            waves.push_back({f, d, a * std::cos(angle), a * std::sin(angle)});
        };
        add(frequency, 3.6 * decay, amplitude * (1 - rest), side + 0.15 * variation(note, 300 + n));
        add(frequency * std::pow(2, cents / 1200), decay, amplitude * rest, side + 0.4 * variation(note, 400 + n));
    }
    // The same level for all the keys, but the highest ones are softer
    const double level = 0.55 * std::pow(loudness, 1.05) * std::min(1.0, std::pow(2, -0.35 * (octaves - 1))) / std::sqrt(std::max(energy, 1e-12));
    for (Wave& wave : waves)
    {
        wave.left *= level;
        wave.right *= level;
    }
    return waves;
}

/// A room: the sound goes around eight paths of different lengths, and what comes out of each one goes into all of them
class Room
{
public:
    Room()
    {
        for (std::size_t i = 0; i < PATHS; i++)
        {
            paths_[i].assign(LENGTHS[i], 0.0f);
            gains_[i] = static_cast<float>(std::pow(10, -3.0 * static_cast<double>(LENGTHS[i]) / SAMPLE_RATE / SECONDS));
        }
    }

    /// It adds the echoes of a sample to the output
    void add(const float& left, const float& right, float& out_left, float& out_right)
    {
        std::array<float, PATHS> heard;
        float sum = 0;
        for (std::size_t i = 0; i < PATHS; i++)
        {
            soft_[i] += 0.42f * (paths_[i][at_[i]] - soft_[i]);  // the walls absorb the high frequencies
            heard[i] = gains_[i] * soft_[i];
            sum += heard[i];
        }
        sum *= 2.0f / PATHS;
        for (std::size_t i = 0; i < PATHS; i++)
        {
            paths_[i][at_[i]] = heard[i] - sum + (i % 2 == 0 ? left : right) + 1e-18f;  // numbers that are almost 0 are very slow
            at_[i] = at_[i] + 1 < paths_[i].size() ? at_[i] + 1 : 0;
            (i % 2 == 0 ? out_left : out_right) += (i % 4 < 2 ? 0.5f : -0.5f) * heard[i];
        }
    }

private:
    static constexpr std::size_t PATHS = 8;
    static constexpr std::array<std::size_t, PATHS> LENGTHS = {1433, 1601, 1867, 2053, 2251, 2399, 2617, 2797};  // samples
    static constexpr double SECONDS = 1.5;  // to be 1000 times weaker

    std::array<std::vector<float>, PATHS> paths_;
    std::array<std::size_t, PATHS> at_ = {};
    std::array<float, PATHS> gains_ = {}, soft_ = {};
};

/// The strings without a hammer, which sound softly with the others while the pedal is down
class FreeStrings
{
public:
    FreeStrings()
    {
        for (std::size_t i = 0; i < COUNT; i++)
        {
            const double angle = 2 * PI * frequency_of(33 + static_cast<double>(i)) / SAMPLE_RATE;
            cos_[i] = static_cast<float>(std::cos(angle));
            sin_[i] = static_cast<float>(std::sin(angle));
        }
    }

    float next(const float& input, const bool& has_pedal)
    {
        const float decay = has_pedal ? 0.99996f : 0.9995f, push = has_pedal ? 0.00006f * input : 0;
        std::array<float, 8> sums = {};
        for (std::size_t i = 0; i < COUNT; i += 8)
            for (std::size_t k = 0; k < 8; k++)
            {
                const float x = re_[i + k], y = im_[i + k], c = cos_[i + k], s = sin_[i + k];
                re_[i + k] = decay * (x * c - y * s) + push + 1e-20f;
                im_[i + k] = decay * (x * s + y * c);
                sums[k] += im_[i + k];
            }
        float sum = 0;
        for (const float& s : sums)
            sum += s;
        return sum;
    }

private:
    static constexpr std::size_t COUNT = 48;
    std::array<float, COUNT> cos_ = {}, sin_ = {}, re_ = {}, im_ = {};
};

/**
 * The notes that are sounding. It can be used from several threads.
 */
class Sound
{
public:
    /**
     * @param note The MIDI number
     * @param loudness From 0 to 1
     */
    void press(const int& note, const double& loudness, const Instrument& instrument)
    {
        Voice voice;
        voice.note = note;
        voice.is_held = true;
        voice.level = 1;  // until it is measured. With 0, the next note of the same chord would replace it
        std::vector<Wave> waves;
        const bool is_piano = instrument.partials.empty();
        // The dampers of the low strings are slower, and the highest strings have none
        const double release = !is_piano ? instrument.release : note > 88 ? 0 : instrument.release * std::pow(2, (note - 60) / 24.0);
        if (is_piano)
        {
            waves = piano_waves(note, loudness);
            voice.knock = static_cast<float>(0.037 * std::pow(loudness, 1.3));
            voice.knock_decay = static_cast<float>(std::exp(-1 / (0.012 * SAMPLE_RATE)));
            voice.knock_softness = static_cast<float>(1 - std::exp(-2 * PI * (500 + 1800 * loudness) / SAMPLE_RATE));
            voice.room = 1;
        }
        else
        {
            const double frequency = frequency_of(note), decay_ratio = std::pow(2, (note - 60) / 24.0);
            for (std::size_t i = 0; i < instrument.partials.size(); i++)
            {
                const Partial& partial = instrument.partials[i];
                if (partial.ratio * frequency > 0.45 * SAMPLE_RATE)
                    break;
                // A key that is hit harder has more of the high partials
                const double amplitude = 0.3 * partial.amplitude * std::pow(loudness, 1 + 0.15 * static_cast<double>(i));
                waves.push_back({partial.ratio * frequency, partial.decay * decay_ratio, amplitude, amplitude});
            }
        }
        voice.release = static_cast<float>(std::exp(-release / SAMPLE_RATE));
        voice.count = std::min(waves.size(), MOST);
        for (std::size_t i = 0; i < voice.count; i++)
        {
            // Each sample, the wave turns and becomes a bit shorter
            const std::complex<double> step = std::polar(std::exp(-waves[i].decay / SAMPLE_RATE), 2 * PI * waves[i].frequency / SAMPLE_RATE);
            voice.re[i] = 1;
            voice.step_re[i] = static_cast<float>(step.real());
            voice.step_im[i] = static_cast<float>(step.imag());
            voice.left[i] = static_cast<float>(waves[i].left);
            voice.right[i] = static_cast<float>(waves[i].right);
        }

        const std::lock_guard<std::mutex> lock(mutex_);
        for (Voice& other : voices_)
            if (other.note == note)  // the hammer hits a string that was sounding
            {
                other.is_held = false;
                other.is_struck = is_piano;
            }
        // Instead of one that is silent, or of the weakest one
        *std::min_element(voices_.begin(), voices_.end(), [](const Voice& a, const Voice& b) { return a.level < b.level; }) = voice;
    }

    void release(const int& note)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        for (Voice& voice : voices_)
            if (voice.note == note)
                voice.is_held = false;
    }

    void release_all()
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        for (Voice& voice : voices_)
            voice.is_held = false;
    }

    /// @param has_pedal The notes go on when their keys go up
    void set_options(const double& volume, const bool& has_pedal)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        volume_ = static_cast<float>(volume);
        has_pedal_ = has_pedal;
    }

    /// @param output The samples of both speakers, one after the other: left, right, left, right...
    void play(float* output, const std::size_t& count)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        for (std::size_t from = 0; from < count; from += BLOCK)
            play_block(output + 2 * from, std::min(BLOCK, count - from));
    }

private:
    static constexpr std::size_t MOST = 80, BLOCK = 128;

    struct Voice
    {
        int note = -1;  // -1: it is silent
        bool is_held = false, is_struck = false;
        float level = 0;                                             // how strong it is now
        float release = 1, gain = 1;                                 // for each sample
        float attack = 0;                                            // from 0 to 1 at the beginning, in 2 ms: without it, there is a click
        float room = 0;                                              // how much of it is heard in the room
        float knock = 0, knock_decay = 0, knock_softness = 0, noise = 0;  // the noise of the hammer
        std::size_t count = 0;                                       // of waves
        std::array<float, MOST> re = {}, im = {}, step_re = {}, step_im = {}, left = {}, right = {};
    };

    void play_block(float* output, const std::size_t& count)
    {
        std::array<float, BLOCK> left = {}, right = {}, room_left = {}, room_right = {};
        for (Voice& voice : voices_)
        {
            if (voice.note < 0)
                continue;
            const float release = voice.is_struck ? STRUCK : voice.is_held || has_pedal_ ? 1 : voice.release;
            for (std::size_t i = 0; i < count; i++)
            {
                // In groups of 8, which the compiler calculates at once
                std::array<float, 8> lefts = {}, rights = {};
                for (std::size_t k = 0; k < voice.count; k += 8)
                    for (std::size_t j = k; j < k + 8; j++)
                    {
                        const float re = voice.re[j] * voice.step_re[j] - voice.im[j] * voice.step_im[j];
                        voice.im[j] = voice.re[j] * voice.step_im[j] + voice.im[j] * voice.step_re[j];
                        voice.re[j] = re;
                        lefts[j - k] += voice.left[j] * voice.im[j];
                        rights[j - k] += voice.right[j] * voice.im[j];
                    }
                float l = 0, r = 0;
                for (std::size_t j = 0; j < 8; j++)
                {
                    l += lefts[j];
                    r += rights[j];
                }
                voice.gain *= release;
                voice.attack = std::min(1.0f, voice.attack + 500.0f / SAMPLE_RATE);
                l *= voice.gain * voice.attack;
                r *= voice.gain * voice.attack;
                if (voice.knock > 1e-6f)
                {
                    random_ = random_ * 1664525u + 1013904223u;
                    voice.noise += voice.knock_softness * (static_cast<float>(random_) / 2147483648.0f - 1 - voice.noise);
                    voice.knock *= voice.knock_decay;
                    l += voice.knock * voice.attack * voice.noise;
                    r += voice.knock * voice.attack * voice.noise;
                }
                left[i] += l;
                right[i] += r;
                room_left[i] += voice.room * l;
                room_right[i] += voice.room * r;
            }
            finish_block(voice);
        }
        for (std::size_t i = 0; i < count; i++)
        {
            const float strings = 0.1f * strings_.next(room_left[i] + room_right[i], has_pedal_);
            float l = left[i] + strings, r = right[i] + strings;
            room_.add(0.3f * (room_left[i] + strings), 0.3f * (room_right[i] + strings), l, r);
            output[2 * i] = std::tanh(volume_ * l);  // from -1 to 1, also with many at once
            output[2 * i + 1] = std::tanh(volume_ * r);
        }
    }

    static void finish_block(Voice& voice)
    {
        voice.level = 0;
        std::size_t last = 0;
        for (std::size_t k = 0; k < voice.count; k++)
        {
            const float size = (std::abs(voice.re[k]) + std::abs(voice.im[k])) * std::max(voice.left[k], voice.right[k]);
            voice.level = std::max(voice.level, voice.gain * size);
            if (size > 1e-7f)
                last = k + 1;
        }
        voice.count = last;  // the high partials end before
        if (voice.level < 3e-5f)
            voice = Voice();
    }

    static constexpr float STRUCK = 0.9992f;  // for each sample

    std::mutex mutex_;  // of all that follows
    std::array<Voice, 64> voices_;
    Room room_;
    FreeStrings strings_;
    std::uint32_t random_ = 1;
    float volume_ = 0.5f;
    bool has_pedal_ = false;
};
}  // namespace sound
