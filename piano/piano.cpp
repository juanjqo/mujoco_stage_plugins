/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

/**
 * A plugin that gives sound to a piano: each key that goes down plays its note, whatever pushes it (the mouse, a robot, etc.). It can
 * also play a song on its own, pushing the keys. The sound is made with miniaudio, which is only in this plugin.
 */

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <complex>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>
#include <mujoco_stage/Plugin.h>
#include <mujoco_stage/Simulator.h>
#include "miniaudio.h"

using mujoco_stage::Simulator;

namespace
{
constexpr int SAMPLE_RATE = 48000;

/***************************
 * The sound
 ***************************/

// A note is a sum of sines (partials), and each one fades at its own rate
struct Partial
{
    double ratio;      // of its frequency to that of the note
    double amplitude;
    double decay;      // per second, for the middle C. Lower notes last longer
};

struct Instrument
{
    std::vector<Partial> partials;  // 8 at most
    double release;                 // decay when the key goes up, per second
};

const std::map<std::string, Instrument> INSTRUMENTS = {
    // The strings of a piano are stiff, so their partials are a bit higher than 2, 3, 4...
    {"piano", {{{1, 1, 1.1}, {2.001, 0.55, 1.5}, {3.004, 0.35, 2.0}, {4.01, 0.2, 2.6}, {5.02, 0.13, 3.3}, {6.035, 0.08, 4.0},
                {7.05, 0.05, 5.0}, {8.08, 0.03, 6.0}}, 18}},
    {"music_box", {{{1, 1, 2.0}, {2.76, 0.25, 6.0}, {5.4, 0.12, 14.0}}, 4}},
    {"organ", {{{1, 1, 0}, {2, 0.6, 0}, {3, 0.3, 0}, {4, 0.3, 0}, {6, 0.12, 0}, {8, 0.1, 0}}, 40}}};

/**
 * The speaker, with the notes that are sounding. It knows nothing about the simulator.
 */
class Speaker
{
public:
    Speaker()
    {
        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        config.playback.format = ma_format_f32;
        config.playback.channels = 1;
        config.sampleRate = SAMPLE_RATE;
        config.dataCallback = [](ma_device* device, void* output, const void*, ma_uint32 count) {
            static_cast<Speaker*>(device->pUserData)->play(static_cast<float*>(output), count);
        };
        config.pUserData = this;
        if (const ma_result result = ma_device_init(nullptr, &config, &device_); result != MA_SUCCESS)
            throw std::runtime_error(std::string("The speaker cannot be opened: ") + ma_result_description(result));
        // Without speakers, miniaudio uses one that does nothing
        const bool is_silent = device_.pContext->backend == ma_backend_null;
        if (is_silent || ma_device_start(&device_) != MA_SUCCESS)
        {
            ma_device_uninit(&device_);
            throw std::runtime_error("This computer has no speaker.");
        }
    }

    ~Speaker() { ma_device_uninit(&device_); }  // it waits for the thread of miniaudio

    Speaker(const Speaker&) = delete;
    Speaker& operator=(const Speaker&) = delete;

    /**
     * @param note The MIDI number: 60 is the middle C, and each one is a semitone
     * @param loudness From 0 to 1
     */
    void press(const int& note, const double& loudness, const Instrument& instrument)
    {
        Voice voice;
        voice.note = note;
        voice.is_held = true;
        voice.release = std::exp(-instrument.release / SAMPLE_RATE);
        const double frequency = 440 * std::pow(2, (note - 69) / 12.0), decay_ratio = std::pow(2, (note - 60) / 24.0);
        for (std::size_t i = 0; i < std::min(instrument.partials.size(), voice.waves.size()); i++)
        {
            const Partial& partial = instrument.partials[i];
            if (partial.ratio * frequency > 0.45 * SAMPLE_RATE)
                break;
            // Each sample, the wave turns and becomes a bit shorter. A key that is hit harder has more of the high partials
            voice.waves[i] = partial.amplitude * std::pow(loudness, 1 + 0.15 * static_cast<double>(i));
            voice.steps[i] = std::polar(std::exp(-partial.decay * decay_ratio / SAMPLE_RATE),
                                        2 * 3.14159265358979 * partial.ratio * frequency / SAMPLE_RATE);
        }
        const std::lock_guard<std::mutex> lock(mutex_);
        _release(note);
        voices_[next_] = voice;
        next_ = (next_ + 1) % voices_.size();  // the oldest one is replaced
    }

    void release(const int& note)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        _release(note);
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
        volume_ = volume;
        has_pedal_ = has_pedal;
    }

private:
    struct Voice
    {
        int note = -1;  // -1: it is silent
        bool is_held = false;
        double release = 0;  // for each sample
        double gain = 1;
        double attack = 0;  // from 0 to 1 at the beginning, in 2 ms: without it, there is a click
        std::array<std::complex<double>, 8> waves = {};
        std::array<std::complex<double>, 8> steps = {};
    };

    void _release(const int& note)
    {
        for (Voice& voice : voices_)
            if (voice.note == note)
                voice.is_held = false;
    }

    // In the thread of miniaudio, some hundreds of times per second
    void play(float* output, const ma_uint32& count)
    {
        std::fill(output, output + count, 0.0f);
        const std::lock_guard<std::mutex> lock(mutex_);
        for (Voice& voice : voices_)
        {
            if (voice.note < 0)
                continue;
            const double release = voice.is_held || has_pedal_ ? 1 : voice.release;
            for (ma_uint32 i = 0; i < count; i++)
            {
                double sum = 0;
                for (std::size_t k = 0; k < voice.waves.size(); k++)
                {
                    voice.waves[k] *= voice.steps[k];
                    sum += voice.waves[k].imag();
                }
                voice.gain *= release;
                voice.attack = std::min(1.0, voice.attack + 500.0 / SAMPLE_RATE);
                output[i] += static_cast<float>(0.3 * voice.gain * voice.attack * sum);
            }
            if (voice.gain * std::abs(voice.waves[0]) < 1e-4)
                voice.note = -1;
        }
        for (ma_uint32 i = 0; i < count; i++)
            output[i] = std::tanh(static_cast<float>(volume_) * output[i]);  // from -1 to 1, also with many at once
    }

    std::mutex mutex_;  // of all that follows, except the device
    std::array<Voice, 48> voices_;
    std::size_t next_ = 0;
    double volume_ = 0.5;
    bool has_pedal_ = false;
    ma_device device_;
};

/***************************
 * The songs
 ***************************/

struct Tone
{
    int note;  // 0: a rest
    double beats;
};

// Ode to Joy, of the Symphony No. 9 of Beethoven (1824): the melody, and the bass
const std::vector<std::vector<Tone>> ODE_TO_JOY = {
    {{64, 1}, {64, 1}, {65, 1}, {67, 1}, {67, 1}, {65, 1}, {64, 1}, {62, 1}, {60, 1}, {60, 1}, {62, 1}, {64, 1}, {64, 1.5}, {62, 0.5}, {62, 2},
     {64, 1}, {64, 1}, {65, 1}, {67, 1}, {67, 1}, {65, 1}, {64, 1}, {62, 1}, {60, 1}, {60, 1}, {62, 1}, {64, 1}, {62, 1.5}, {60, 0.5}, {60, 2},
     {62, 1}, {62, 1}, {64, 1}, {60, 1}, {62, 1}, {64, 0.5}, {65, 0.5}, {64, 1}, {60, 1},
     {62, 1}, {64, 0.5}, {65, 0.5}, {64, 1}, {62, 1}, {60, 1}, {62, 1}, {55, 2},
     {64, 1}, {64, 1}, {65, 1}, {67, 1}, {67, 1}, {65, 1}, {64, 1}, {62, 1}, {60, 1}, {60, 1}, {62, 1}, {64, 1}, {62, 1.5}, {60, 0.5}, {60, 2}},
    {{48, 2}, {52, 2}, {55, 2}, {50, 2}, {48, 2}, {52, 2}, {50, 2}, {55, 2},
     {48, 2}, {52, 2}, {55, 2}, {50, 2}, {48, 2}, {52, 2}, {55, 2}, {48, 2},
     {55, 2}, {52, 2}, {55, 2}, {52, 2}, {55, 2}, {52, 2}, {50, 2}, {0, 2},
     {48, 2}, {52, 2}, {55, 2}, {50, 2}, {48, 2}, {52, 2}, {55, 2}, {48, 2}}};

const std::map<std::string, std::vector<std::vector<Tone>>> SONGS = {{"none", {}}, {"ode_to_joy", ODE_TO_JOY}};
}  // namespace

class Piano : public mujoco_stage::Plugin
{
public:
    Piano()
    {
        add_number_setting("volume", 0.5, 0, 1);
        add_choice_setting("instrument", "piano", {"piano", "music_box", "organ"});
        add_setting("pedal", false, "The notes go on when their keys go up");
        add_setting("click", true, "A click on a key plays it, instead of selecting it");
        add_choice_setting("song", "none", {"none", "ode_to_joy"}, "The piano plays it on its own, again and again");
        add_number_setting("tempo", 110.0, 40, 200, "Of the song, in beats per minute");
    }

    void start(Simulator& sim) override
    {
        speaker_ = std::make_unique<Speaker>();
        find_keys(sim);
        last_time_ = sim.get_simulation_time();
    }

    void stop(Simulator& sim) override
    {
        speaker_.reset();
        clicks_.clear();
        push(sim, {});
    }

    void model_changed(Simulator& sim) override
    {
        speaker_->release_all();
        find_keys(sim);
    }

    // The keys that are clicked, which the window selects. before_step() pushes them
    void update(Simulator& sim) override
    {
        const std::string body = sim.get_selected_body();
        const bool is_new = body != selected_;
        selected_ = body;
        if (!get_setting("click").as_bool() || std::find(names_.begin(), names_.end(), body) == names_.end())
            return;
        if (!sim.is_simulation_running())
        {
            if (is_new)
                sim.show_assistant_message("Start the simulation to play the piano: press Space.");
            return;
        }
        {
            const std::lock_guard<std::mutex> lock(clicked_mutex_);
            clicked_.push_back(body);
        }
        sim.select("");  // so that the same key can be clicked again
        selected_.clear();
    }

    bool has_before_step() const override { return true; }

    void before_step(Simulator& sim) override
    {
        const double time = sim.get_simulation_time();
        if (time < last_time_)  // the simulation was reset
        {
            beat_ = 0;
            clicks_.clear();
        }
        const double elapsed = std::max(0.0, time - last_time_);
        last_time_ = time;
        if (keys_.empty())
            return;
        {
            const std::lock_guard<std::mutex> lock(clicked_mutex_);
            for (const std::string& name : clicked_)
                clicks_[name] = time + CLICK_DURATION;
            clicked_.clear();
        }
        speaker_->set_options(get_setting("volume").as_double(), get_setting("pedal").as_bool());
        play_song(sim, elapsed);

        const Eigen::VectorXd angles = sim.get_joint_positions(names_), speeds = sim.get_joint_velocities(names_);
        for (std::size_t i = 0; i < keys_.size(); i++)
        {
            Key& key = keys_[i];
            const Eigen::Index j = static_cast<Eigen::Index>(i);
            if (!key.is_down && angles(j) > DOWN)
            {
                key.is_down = true;
                // As in a real piano, the speed of the key is what makes the note loud or soft
                speaker_->press(key.note, std::clamp(speeds(j) / FASTEST, 0.1, 1.0), INSTRUMENTS.at(get_setting("instrument").as_text()));
            }
            else if (key.is_down && angles(j) < UP)
            {
                key.is_down = false;
                speaker_->release(key.note);
            }
        }
    }

private:
    struct Key
    {
        int note;
        bool is_down = false;
    };

    // The keys go from 0 to 0.05 rad (see piano.xml). A note starts at DOWN and ends at UP: with only one limit, a key that trembles
    // there would play many
    static constexpr double DOWN = 0.03, UP = 0.02;
    static constexpr double CLICK_DURATION = 0.4;  // s
    static constexpr double FASTEST = 3.5;  // rad/s, for the loudest note

    // The joints key_<MIDI number>, also with a prefix: that of the piano in the scene
    void find_keys(Simulator& sim)
    {
        names_.clear();
        keys_.clear();
        for (const std::string& name : sim.get_joint_names(true))
        {
            const std::size_t digits = name.find_last_not_of("0123456789") + 1;
            const std::size_t count = name.size() - digits;
            if (count < 1 || count > 3 || digits < 4 || name.compare(digits - 4, 4, "key_") != 0)
                continue;
            names_.push_back(name);
            keys_.push_back({std::stoi(name.substr(digits))});
        }
    }

    void play_song(Simulator& sim, const double& elapsed)
    {
        const std::string song = get_setting("song").as_text();
        if (song != song_)
        {
            song_ = song;
            beat_ = 0;
        }
        std::map<int, double> notes;  // those that must be down now, and the torque of each one
        double end = 0;
        double torque = 0.25;  // the melody, and then the bass, which is softer
        for (const std::vector<Tone>& hand : SONGS.at(song))
        {
            double start = 0;
            for (const Tone& tone : hand)
            {
                // It goes up a bit before the next one, which can be the same
                if (tone.note > 0 && beat_ >= start && beat_ < start + tone.beats - 0.2)
                    notes.emplace(tone.note, torque);
                start += tone.beats;
            }
            end = std::max(end, start);
            torque = 0.15;
        }
        beat_ += elapsed * get_setting("tempo").as_double() / 60;
        if (beat_ > end + 2)
            beat_ = 0;
        push(sim, notes);
    }

    // Turns down the keys of these notes and those that were clicked, and stops pushing the others
    void push(Simulator& sim, const std::map<int, double>& notes)
    {
        std::set<std::string> pushed;
        for (std::size_t i = 0; i < keys_.size(); i++)
        {
            const auto note = notes.find(keys_[i].note);
            const auto click = clicks_.find(names_[i]);
            double torque = note != notes.end() ? note->second : 0;
            if (click != clicks_.end() && last_time_ < click->second)
                torque = 0.25;
            if (torque > 0)
            {
                sim.set_external_wrench(names_[i], DQ_robotics::E_ * (torque * DQ_robotics::i_));  // each body has the name of its joint
                pushed.insert(names_[i]);
            }
            else if (pushed_.count(names_[i]) > 0)
                sim.set_external_wrench(names_[i], DQ_robotics::DQ(0));
        }
        pushed_ = pushed;
    }

    std::unique_ptr<Speaker> speaker_;
    std::vector<std::string> names_;  // of the joints
    std::vector<Key> keys_;           // the same ones
    std::set<std::string> pushed_;
    std::string selected_;  // the body, in the window
    std::mutex clicked_mutex_;
    std::vector<std::string> clicked_;      // from update() to before_step(), which are in different threads
    std::map<std::string, double> clicks_;  // the time until which each key is pushed
    std::string song_;
    double beat_ = 0;  // of the song
    double last_time_ = 0;
};

MUJOCO_STAGE_PLUGIN(Piano)
