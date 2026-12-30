/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

/**
 * A plugin that plays a sound when two bodies hit each other. mujoco_stage has no sound: miniaudio gives it, and it is only in
 * this plugin. README.md explains the code step by step.
 */

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <utility>
#include <mujoco_stage/Plugin.h>
#include <mujoco_stage/Simulator.h>
#include "miniaudio.h"

using mujoco_stage::Simulator;

namespace
{
constexpr int SAMPLE_RATE = 48000;

// How a material sounds
struct Material
{
    double frequency;  // of its lowest note, in Hz
    double duration;   // until it is almost silent, in seconds
};

const std::map<std::string, Material> MATERIALS = {{"wood", {320, 0.12}}, {"plastic", {620, 0.07}}, {"metal", {900, 1.5}}};

/**
 * The speaker. It knows nothing about the simulator: it only plays the hits that it is given.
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

    /// @param pitch Multiplies the frequency of the material
    void hit(const Material& material, const double& pitch, const double& loudness)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        notes_[next_] = {material.frequency * pitch, material.duration, loudness, 0};
        next_ = (next_ + 1) % notes_.size();  // the oldest one is replaced
    }

private:
    struct Note
    {
        double frequency = 0;
        double duration = 0;
        double loudness = 0;
        double time = 0;
    };

    // In the thread of miniaudio, some hundreds of times per second
    void play(float* output, const ma_uint32& count)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        for (ma_uint32 i = 0; i < count; i++)
        {
            double sum = 0;
            for (Note& note : notes_)
            {
                if (note.time >= note.duration)
                    continue;
                // A bar that is hit vibrates at these frequencies, and the high ones end sooner
                const double x = 2 * 3.14159265358979 * note.frequency * note.time, decay = 7 * note.time / note.duration;
                sum += note.loudness * (0.6 * std::sin(x) * std::exp(-decay) + 0.3 * std::sin(2.76 * x) * std::exp(-2 * decay)
                                        + 0.1 * std::sin(5.4 * x) * std::exp(-4 * decay));
                note.time += 1.0 / SAMPLE_RATE;
            }
            output[i] = static_cast<float>(std::tanh(sum));  // from -1 to 1, also with many at once
        }
    }

    std::mutex mutex_;  // of the notes
    std::array<Note, 32> notes_;
    std::size_t next_ = 0;
    ma_device device_;
};
}  // namespace

class Sound : public mujoco_stage::Plugin
{
public:
    Sound()
    {
        add_number_setting("volume", 0.5, 0, 1);
        add_number_setting("min_force", 5.0, 0, 100, "Weaker hits are silent (N)");
        add_choice_setting("material", "wood", {"wood", "plastic", "metal"});
    }

    void start(Simulator&) override { speaker_ = std::make_unique<Speaker>(); }
    void stop(Simulator&) override { speaker_.reset(); }
    void model_changed(Simulator&) override { last_time_ = -1; }

    bool has_before_step() const override { return true; }

    void before_step(Simulator& sim) override
    {
        const double time = sim.get_simulation_time();
        // A new scene, or a reset: what is already touching does not sound
        if (last_time_ < 0 || time < last_time_)
        {
            touches_.clear();
            quiet_until_ = time + SEPARATION;
        }
        last_time_ = time;

        // The force between each two bodies: they can touch at many points
        std::map<Pair, double> forces;
        for (const Simulator::Contact& contact : sim.get_contacts("world"))
            forces[std::minmax(contact.body, contact.other_body)] += contact.force.vec3().norm();

        const double min_force = get_setting("min_force").as_double();
        for (const auto& [pair, force] : forces)
        {
            const auto touch = touches_.find(pair);
            const bool is_new = touch == touches_.end() || time - touch->second > SEPARATION;
            touches_[pair] = time;
            if (is_new && time > quiet_until_ && force > min_force)
                speaker_->hit(MATERIALS.at(get_setting("material").as_text()), pitch_of(pair),
                              get_setting("volume").as_double() * std::min(1.0, std::sqrt(force / LOUDEST)));
        }
    }

private:
    using Pair = std::pair<std::string, std::string>;
    static constexpr double SEPARATION = 0.03;  // seconds without touching, for another hit. An object at rest trembles
    static constexpr double LOUDEST = 500;      // N

    // Each two bodies have their own note, always the same
    static double pitch_of(const Pair& pair)
    {
        return 0.8 + 0.1 * static_cast<double>(std::hash<std::string>()(pair.first + pair.second) % 8);
    }

    std::unique_ptr<Speaker> speaker_;
    std::map<Pair, double> touches_;  // when they last touched
    double last_time_ = -1;
    double quiet_until_ = 0;
};

MUJOCO_STAGE_PLUGIN(Sound)
