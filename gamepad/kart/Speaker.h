/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

/**
 * The sounds of the kart, computed as they play: there are no recordings. They know nothing about the simulator.
 */

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <stdexcept>
#include <string>
#include <vector>
#include "miniaudio.h"

/// What sounds now
struct KartSound
{
    double speed = 0;     // m/s
    double throttle = 0;  // these ones, from 0 to 1
    double skid = 0;
    double grass = 0;
    double turbo = 0;
    double volume = 0;    // of everything: 0 if the simulation is paused
};

class KartSynthesizer
{
public:
    static constexpr int SAMPLE_RATE = 48000;

    void set(const KartSound& sound)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        target_ = sound;
    }

    /// @param strength From 0 to 1
    void hit(const double& strength)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        hit_ = std::max(hit_, strength);
        hit_time_ = 0;
    }

    /// Notes one after the other: their frequencies (Hz), and how long each one is (s)
    void beep(const std::vector<double>& frequencies, const double& duration)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        notes_ = frequencies;
        note_duration_ = duration;
        note_time_ = 0;
    }

    void play(float* output, const std::size_t& count)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        for (std::size_t n = 0; n < count; n++)
            output[n] = static_cast<float>(next());
    }

private:
    static constexpr double DT = 1.0 / SAMPLE_RATE, TURN = 2 * 3.14159265358979;

    /// It lets pass what is around a frequency. The higher the q, the narrower
    struct Filter
    {
        double low = 0, band = 0;
        double operator()(const double& input, const double& frequency, const double& q)
        {
            const double f = 2 * std::sin(TURN/2 * frequency / SAMPLE_RATE);
            low += f*band;
            band += f*(input - low - band/q);
            return band;
        }
    };

    std::mutex mutex_;
    KartSound target_, now_;  // now_ follows target_, without jumps
    double phase_ = 0, revolutions_ = 0.25, wobble_ = 0;
    std::array<double, 2> blasts_{};               // of the two exhausts
    std::array<std::array<Filter, 4>, 2> pipes_;  // what resounds in them
    double hit_ = 0, hit_time_ = 0;
    std::vector<double> notes_;
    double note_duration_ = 0, note_time_ = 0, note_phase_ = 0;
    std::uint32_t seed_ = 1;
    double muffled_ = 0, rough_ = 0;
    Filter squeal_, squeal_2_, wind_, whistle_;

    double noise()  // from -1 to 1
    {
        seed_ = seed_*1664525u + 1013904223u;
        return seed_ / 2147483648.0 - 1;
    }

    /// A V8: eight explosions each two turns, at equal times, but each exhaust has its four at unequal ones. That is its rumble
    double engine(const double& white)
    {
        constexpr std::array<int, 8> EXHAUSTS{0, 1, 0, 1, 1, 0, 1, 0};  // of the cylinders 1-5-4-8-6-3-7-2, as the V8 of a Ford Mustang
        constexpr std::array<double, 8> FORCES{1.0, 0.80, 1.10, 0.92, 0.74, 1.06, 0.95, 0.84};
        const double rpm = 680 + 6300*std::max(0.0, revolutions_ - 0.25);
        const double before = phase_;
        phase_ += DT * rpm / 60 * 4;
        if (std::floor(phase_) > std::floor(before))
        {
            phase_ = std::fmod(phase_, 8.0);
            const auto cylinder = static_cast<std::size_t>(phase_);
            // At low revolutions they are more unequal. Without throttle, some explode late, in the pipe
            const double unequal = 0.45 * std::exp(-(rpm - 680) / 1500);
            const bool pop = now_.throttle < 0.15 && rpm > 2200 && noise() > 0.86;
            blasts_[static_cast<std::size_t>(EXHAUSTS[cylinder])] += FORCES[cylinder] * (1 + unequal*noise()) * (0.5 + 0.7*now_.throttle) + (pop ? 2.2 : 0);
        }
        double sum = 0;
        for (std::size_t n = 0; n < 2; n++)
        {
            blasts_[n] -= blasts_[n] * DT / (0.0022 + 1.6/rpm);
            const double blast = blasts_[n] * (1 + 0.45*white);
            const double pipe = n == 0 ? 1.0 : 1.13;  // one is shorter
            sum += (n == 0 ? 1.0 : 0.72) * (0.55*pipes_[n][0](blast, 68*pipe, 1.6) + 0.42*pipes_[n][1](blast, 148*pipe, 2.2)
                                            + 0.30*pipes_[n][2](blast, 390*pipe, 2.0) + (0.10 + 0.18*now_.throttle + 0.22*rpm/7000)*pipes_[n][3](blast, 1050*pipe, 1.4));
        }
        // The louder, the rougher
        return std::tanh((3.4 + 1.4*now_.throttle) * sum) * (0.24 + 0.07*now_.throttle);
    }

    double next()
    {
        const auto follow = [](double& value, const double& target, const double& seconds) { value += (target - value) * DT / seconds; };
        follow(now_.speed, target_.speed, 0.05);
        follow(now_.throttle, target_.throttle, 0.06);
        follow(now_.skid, target_.skid, 0.07);
        follow(now_.grass, target_.grass, 0.1);
        follow(now_.turbo, target_.turbo, 0.12);
        follow(now_.volume, target_.volume, 0.03);
        const double white = noise();
        wobble_ += DT;

        // The engine turns faster in each gear, up to the next one
        const std::array<double, 5> gears{0, 6, 10.5, 15.5, 27};
        const double speed = std::min(std::abs(now_.speed), 26.9);
        std::size_t gear = 0;
        while (speed >= gears[gear + 1])
            gear++;
        const double part = (speed - gears[gear]) / (gears[gear + 1] - gears[gear]);
        const double turning = gear == 0 ? 0.25 + 0.75*part : 0.55 + 0.45*part;
        follow(revolutions_, std::min(1.25, turning + 0.10*now_.throttle + 0.15*now_.skid + 0.15*now_.turbo), 0.07);
        double sound = engine(white);

        // The tires that slide, with two notes that tremble, and their rub
        const double shake = 1 + 0.035*std::sin(TURN*5.1*wobble_) + 0.02*std::sin(TURN*13.7*wobble_);
        sound += now_.skid * (0.055*squeal_(white, 860*shake, 28) + 0.035*squeal_2_(white, 1330*shake, 24) + 0.02*white);

        // The grass, below
        follow(muffled_, white, 1 / (TURN*260));
        sound += 1.1 * now_.grass * muffled_;

        // The turbo: a roar and a whistle that rises
        follow(rough_, white, 1 / (TURN*520));
        sound += now_.turbo * (0.75*rough_ + 0.10*wind_(white, 500 + 900*now_.turbo, 1.5) + 0.045*whistle_(white, 900 + 1500*now_.turbo, 14));

        if (hit_ > 0)
        {
            hit_time_ += DT;
            sound += hit_ * (0.6*std::sin(TURN*(62*hit_time_ + 1.6*(1 - std::exp(-18*hit_time_)))) + 1.0*rough_) * std::exp(-11*hit_time_);
            if (hit_time_ > 0.6)
                hit_ = 0;
        }
        sound *= now_.volume;

        const double end = note_duration_ * static_cast<double>(notes_.size());
        if (note_time_ < end)
        {
            const std::size_t note = std::min(static_cast<std::size_t>(note_time_ / note_duration_), notes_.size() - 1);
            const double inside = note_time_ - static_cast<double>(note)*note_duration_;
            note_phase_ += TURN * DT * notes_[note];
            const double shape = std::min({1.0, inside / 0.004, (note_duration_ - inside) / 0.02});
            sound += 0.16 * target_.volume * shape * (std::sin(note_phase_) + 0.33*std::sin(3*note_phase_) + 0.15*std::sin(5*note_phase_));
            note_time_ += DT;
        }
        return std::tanh(1.3*sound);
    }
};

/// It throws if the computer has no speaker
class Speaker : public KartSynthesizer
{
public:
    Speaker()
    {
        ma_device_config config = ma_device_config_init(ma_device_type_playback);
        config.playback.format = ma_format_f32;
        config.playback.channels = 1;
        config.sampleRate = SAMPLE_RATE;
        config.dataCallback = [](ma_device* device, void* output, const void*, ma_uint32 count)
        { static_cast<Speaker*>(device->pUserData)->play(static_cast<float*>(output), count); };
        config.pUserData = this;
        if (const ma_result result = ma_device_init(nullptr, &config, &device_); result != MA_SUCCESS)
            throw std::runtime_error(std::string("The speaker cannot be opened: ") + ma_result_description(result));
        const bool is_silent = device_.pContext->backend == ma_backend_null;  // miniaudio uses it without speakers
        if (is_silent || ma_device_start(&device_) != MA_SUCCESS)
        {
            ma_device_uninit(&device_);
            throw std::runtime_error("This computer has no speaker.");
        }
    }
    ~Speaker() { ma_device_uninit(&device_); }  // it waits for the thread of miniaudio
    Speaker(const Speaker&) = delete;
    Speaker& operator=(const Speaker&) = delete;

private:
    ma_device device_;
};
