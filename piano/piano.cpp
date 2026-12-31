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
#include "drawing.h"
#include "screen.h"
#include "midi.h"
#include "miniaudio.h"
#include "songs.h"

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

// The capybara that says the credits of a song: its composer, if there is one. For the others, the one with a wig
const std::map<std::string, Simulator::CAPPY> CAPPIES = {
    {"ode_to_joy", Simulator::CAPPY::BEETHOVEN}, {"ninth_symphony", Simulator::CAPPY::BEETHOVEN}, {"fur_elise", Simulator::CAPPY::BEETHOVEN},
    {"rondo_alla_turca", Simulator::CAPPY::MOZART}, {"jingle_bells", Simulator::CAPPY::CELEBRATING}};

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
}  // namespace

class Piano : public mujoco_stage::Plugin
{
public:
    Piano()
    {
        add_number_setting("volume", 0.5, 0, 1);
        add_choice_setting("instrument", "piano", {"piano", "music_box", "organ"});
        add_setting("pedal", false, "The notes go on when their keys go up");
        add_setting("bars", true, "The notes of the song fall on the keys");
        add_setting("score", true, "A screen shows the score of the song");
        add_setting("colors", true, "The keys that are down have the color of who plays them");
        add_setting("click", true, "A click on a key plays it, instead of selecting it");
        add_choice_setting("song", "none", {"none", "ode_to_joy", "rondo_alla_turca", "canon_in_d", "ninth_symphony", "fur_elise", "jingle_bells", "midi_file"},
                           "The piano plays it on its own, again and again");
        add_file_setting("midi_file", "", {".mid", ".midi"}, "What it plays, if song is midi_file");
        add_number_setting("speed", 1.0, 0.25, 2, "Of the song");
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
        screen_.clear(sim);
        drawing_.clear(sim);
        clicks_.clear();
        push(sim, {});
    }

    void model_changed(Simulator& sim) override
    {
        speaker_->release_all();
        find_keys(sim);
    }

    void update(Simulator& sim) override
    {
        draw(sim);
        find_clicks(sim);
    }

    bool has_before_step() const override { return true; }

    void before_step(Simulator& sim) override
    {
        const double time = sim.get_simulation_time();
        if (time < last_time_)  // the simulation was reset
        {
            beat_ = -Drawing::LEAD;
            clicks_.clear();
        }
        const double elapsed = std::max(0.0, time - last_time_);
        last_time_ = time;
        if (keys_.empty())
            return;
        {
            const std::lock_guard<std::mutex> lock(shared_mutex_);
            for (const std::string& name : shared_.clicked)
                clicks_[name] = time + CLICK_DURATION;
            shared_.clicked.clear();
        }
        play_song(sim, elapsed);

        const Eigen::VectorXd angles = sim.get_joint_positions(names_), speeds = sim.get_joint_velocities(names_);
        for (std::size_t i = 0; i < keys_.size(); i++)
        {
            Key& key = keys_[i];
            const Eigen::Index j = static_cast<Eigen::Index>(i);
            if (!key.is_down && angles(j) > DOWN)
            {
                key.is_down = true;
                const auto push = pushes_.find(key.note);
                key.part = push != pushes_.end() ? push->second.part : Part::OTHER;
                // As in a real piano, the speed of the key is what makes the note loud or soft
                speaker_->press(key.note, std::clamp(std::pow(std::max(0.0, speeds(j)) / FASTEST, 2), 0.05, 1.0), INSTRUMENTS.at(get_setting("instrument").as_text()));
            }
            else if (key.is_down && angles(j) < UP)
            {
                key.is_down = false;
                key.part = Part::NOBODY;
                speaker_->release(key.note);
            }
        }

        const std::lock_guard<std::mutex> lock(shared_mutex_);
        shared_.song = song_;
        shared_.beat = beat_;
        shared_.parts.resize(keys_.size());
        std::transform(keys_.begin(), keys_.end(), shared_.parts.begin(), [](const Key& key) { return key.part; });
    }

private:
    struct Key
    {
        int note;
        bool is_down = false;
        Part part = Part::NOBODY;  // who plays it
    };

    struct Push
    {
        double torque = 0;
        Part part = Part::NOBODY;
    };

    // Between update(), in the main thread, and before_step(), in that of the simulation
    struct Shared
    {
        std::vector<std::string> clicked;
        std::shared_ptr<const Song> song;
        double beat = 0;
        std::vector<Part> parts;  // of each key
    };

    // The keys go from 0 to 0.05 rad (see piano.xml). A note starts at DOWN and ends at UP: with only one limit, a key that trembles
    // there would play many
    static constexpr double DOWN = 0.03, UP = 0.02;
    static constexpr double KEY_TIME = 0.08;  // s, enough for a key to go up and sound again
    static constexpr double CLICK_DURATION = 0.4;  // s
    static constexpr double FASTEST = 3.5;  // rad/s, for the loudest note

    void draw(Simulator& sim)
    {
        // A recording has its own bars and colors
        if (sim.is_replaying() != is_replaying_)
        {
            is_replaying_ = !is_replaying_;
            screen_.clear(sim);
            drawing_.clear(sim);
        }
        if (is_replaying_)
            return;
        if (has_new_keys_)
        {
            std::vector<int> notes;
            for (const Key& key : keys_)
                notes.push_back(key.note);
            screen_.clear(sim);
            drawing_.set_keys(sim, names_, notes);
            has_new_keys_ = false;
        }
        Shared now;
        {
            const std::lock_guard<std::mutex> lock(shared_mutex_);
            now = shared_;
        }
        if (!get_setting("colors").as_bool())
            std::fill(now.parts.begin(), now.parts.end(), Part::NOBODY);
        drawing_.draw_keys(sim, now.parts);
        const bool has_song = now.song && !now.song->notes.empty() && drawing_.has_keys(), has_bars = get_setting("bars").as_bool(),
                   has_screen = has_song && get_setting("score").as_bool();
        if (now.song != drawn_song_ || !has_bars || has_screen != had_screen_)
            drawing_.clear_bars(sim);
        drawn_song_ = now.song;
        had_screen_ = has_screen;
        if (has_song && has_bars)
            drawing_.draw_bars(sim, *now.song, now.beat, has_screen ? Screen::LONGEST_BAR : 1e9);
        if (has_screen)
            screen_.draw(sim, drawing_.middle(), now.song, now.beat, has_bars);
        else
            screen_.clear(sim);
    }

    // The keys that are clicked, which the window selects. before_step() pushes them
    void find_clicks(Simulator& sim)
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
            const std::lock_guard<std::mutex> lock(shared_mutex_);
            shared_.clicked.push_back(body);
        }
        sim.select("");  // so that the same key can be clicked again
        selected_.clear();
    }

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
        has_new_keys_ = true;
        const std::lock_guard<std::mutex> lock(shared_mutex_);
        shared_.parts.clear();
    }

    void play_song(Simulator& sim, const double& elapsed)
    {
        const std::string name = get_setting("song").as_text(), file = name == "midi_file" ? get_setting("midi_file").as_text() : "";
        if (!song_ || name != song_name_ || file != midi_file_)
        {
            song_name_ = name;
            midi_file_ = file;
            song_ = name == "midi_file" ? load_midi(sim, file) : songs_.at(name);
            beat_ = -Drawing::LEAD;  // the first bars fall before the first note
            const auto cappy = CAPPIES.find(name);
            if (const std::string& credits = song_->credits; !credits.empty())
                sim.show_assistant_message(credits, Simulator::MESSAGE::INFO, cappy != CAPPIES.end() ? cappy->second : Simulator::CAPPY::NEWTON);
        }
        const Song& song = *song_;
        const double tempo = get_setting("speed").as_double() * song.tempo / 60;  // beats per second
        pushes_.clear();
        for_each_note(song, beat_, beat_, [&](const std::size_t& i) {
            const Note& note = song.notes[i];
            // It goes up a bit before the next one, which can be the same
            const double beats = std::max(0.5 * note.beats, note.beats - KEY_TIME * tempo);
            if (beat_ >= note.start && beat_ < note.start + beats)
            {
                pushes_[note.key] = {0.1 + 0.3 * note.strength, note.part};
            }
        });
        // The pedal goes up for a moment when the chord changes, so that the notes of the previous one end
        const bool has_pedal = (!song.notes.empty() && beat_ >= song.pedal_from && std::fmod(beat_, 2) > KEY_TIME * tempo) ||
                               std::any_of(song.pedals.begin(), song.pedals.end(),
                                           [this](const auto& pedal) { return beat_ >= pedal.first && beat_ < pedal.second; });
        speaker_->set_options(get_setting("volume").as_double(), has_pedal || get_setting("pedal").as_bool());

        beat_ += elapsed * tempo;
        if (beat_ > song.beats)
            beat_ = -Drawing::LEAD;
        push(sim, pushes_);
    }

    // The song of a MIDI file, or an empty one, and Cappy says why
    std::shared_ptr<const Song> load_midi(Simulator& sim, const std::string& file) const
    {
        const std::filesystem::path path = midi::path_of(file);
        if (path.empty())
        {
            sim.show_assistant_message("Choose a MIDI file (.mid) in the setting midi_file of the piano.");
            return std::make_shared<Song>();
        }
        const std::string name = path.filename().u8string();
        try
        {
            Song song = prepare(midi::load(path));
            const long lost = std::count_if(song.notes.begin(), song.notes.end(), [this](const Note& note) {
                return std::none_of(keys_.begin(), keys_.end(), [&note](const Key& key) { return key.note == note.key; });
            });
            const long seconds = std::lround(song.beats * 60 / song.tempo);
            song.credits = name + ": " + std::to_string(song.notes.size()) + " notes, " + std::to_string(seconds / 60) + " min " +
                           std::to_string(seconds % 60) + " s.";
            if (lost > 0)
                song.credits += " This piano does not have the keys of " + std::to_string(lost) + " of them.";
            return std::make_shared<Song>(std::move(song));
        }
        catch (const std::exception& e)
        {
            sim.show_assistant_message("The piano cannot play " + name + ": " + e.what() + ".", Simulator::MESSAGE::WARNING,
                                       Simulator::CAPPY::WARNING);
            return std::make_shared<Song>();
        }
    }

    // Turns down the keys of these notes and those that were clicked, and stops pushing the others
    void push(Simulator& sim, const std::map<int, Push>& notes)
    {
        std::set<std::string> pushed;
        for (std::size_t i = 0; i < keys_.size(); i++)
        {
            const auto note = notes.find(keys_[i].note);
            const auto click = clicks_.find(names_[i]);
            double torque = note != notes.end() ? note->second.torque : 0;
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
    std::mutex shared_mutex_;
    Shared shared_;
    Drawing drawing_;
    Screen screen_;
    std::shared_ptr<const Song> drawn_song_;
    bool had_screen_ = false;
    bool has_new_keys_ = false;
    bool is_replaying_ = false;
    std::map<int, Push> pushes_;            // the notes of the song that must be down now
    std::map<std::string, double> clicks_;  // the time until which each key is pushed
    const std::map<std::string, std::shared_ptr<const Song>> songs_ = songs();
    std::shared_ptr<const Song> song_;  // the one that it plays
    std::string song_name_, midi_file_;
    double beat_ = 0;  // of the song
    double last_time_ = 0;
};

MUJOCO_STAGE_PLUGIN(Piano)
