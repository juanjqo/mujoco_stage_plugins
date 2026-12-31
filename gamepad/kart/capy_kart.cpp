/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

/**
 * Capy Kart: a capybara races in its kart, and you drive it with the gamepad. Without one, it drives alone.
 *
 * The race is a plugin too: it drives the kart before each step of the physics, and shows the circuit in the Plugins panel.
 */

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>
#include <mujoco_stage/Plugin.h>
#include <mujoco_stage/SceneBuilder.h>
#include <mujoco_stage/Simulator.h>
#include <mujoco_stage_plugins/Gamepad.h>
#include "Speaker.h"

using DQ_robotics::DQ;
using DQ_robotics::E_;
using DQ_robotics::i_;
using DQ_robotics::j_;
using DQ_robotics::k_;
using Eigen::Vector2d;
using Eigen::Vector3d;
using mujoco_stage::Plugin;
using mujoco_stage::PluginDrawing;
using mujoco_stage::SceneBuilder;
using mujoco_stage::Simulator;
using mujoco_stage_plugins::Gamepad;

namespace
{

const std::string KART = "kart_body";
const double SAMPLE = 0.5;       // m, between the points of circuit.csv
const double HALF_ROAD = 4.7;    // m, with its curbs
const double WHEELBASE = 1.15;   // m
const double TRACK = 1.0;        // m, between the front wheels
const double MASS = 142;         // kg, with the capybara
const double COUNTDOWN = 3;      // s
const double TURBO = 2.5;        // s, when it is full
const double FRONT_RADIUS = 0.17, REAR_RADIUS = 0.21;  // m

double clamp(const double& value, const double& min, const double& max) { return std::min(max, std::max(min, value)); }

DQ to_dq(const Vector3d& v) { return v.x()*i_ + v.y()*j_ + v.z()*k_; }

std::string to_time(const double& seconds)
{
    char text[32];
    std::snprintf(text, sizeof(text), "%d:%05.2f", static_cast<int>(seconds) / 60, std::fmod(seconds, 60.0));
    return text;
}

/// The points of the center of the road, in a loop. The race goes in their order, from the line
class Circuit
{
public:
    explicit Circuit(const std::string& file_name)
    {
        std::ifstream file(file_name);
        char comma;
        for (Vector2d p; file >> p.x() >> comma >> p.y();)
            points_.push_back(p);
        if (points_.size() < 10)
            throw std::runtime_error("Cannot read the circuit in " + file_name);
    }
    int size() const { return static_cast<int>(points_.size()); }
    Vector2d point(const int& i) const { return points_[static_cast<std::size_t>(((i % size()) + size()) % size())]; }
    Vector2d direction(const int& i) const { return (point(i + 1) - point(i - 1)).normalized(); }
    Vector2d left(const int& i) const { return {-direction(i).y(), direction(i).x()}; }
    /// Of the curve: positive to the left
    double curvature(const int& i) const
    {
        const Vector2d a = direction(i - 3), b = direction(i + 3);
        return std::atan2(a.x()*b.y() - a.y()*b.x(), a.dot(b)) / (6*SAMPLE);
    }
    /// The nearest one to p, among those around i
    int nearest(const Vector2d& p, const int& i, const int& range) const
    {
        int best = i;
        for (int n = i - range; n <= i + range; n++)
            if ((point(n) - p).squaredNorm() < (point(best) - p).squaredNorm())
                best = n;
        return best;
    }

private:
    std::vector<Vector2d> points_;
};

class Race : public Plugin
{
public:
    Race(const Circuit& circuit, const std::shared_ptr<Gamepad>& gamepad) : circuit_(circuit), gamepad_(gamepad)
    {
        add_choice_setting("camera", "chase", {"chase", "driver"}, "Behind the kart, or what the capybara sees");
        add_setting("autopilot", false, "The capybara drives alone, as it does without a gamepad");
        add_number_setting("volume", 0.6, 0, 1, "Of the sounds");
        add_button("Start again", "From the line, with the cones in their places");
        add_button("Back to the road", "If the kart got stuck");
    }

    void start(Simulator& sim) override
    {
        for (int n = 0; n < 3; n++)
            sim.add_zone(lamp(n), lamp(n), Simulator::TRAIL_SOURCE::SITE, Simulator::ZONE::SPHERE, {0.2, 0, 0}, OFF);
        for (const std::string camera : {"chase_", "kart_driver_"})
        {
            const auto site = Simulator::TRAIL_SOURCE::SITE;
            sim.add_text(camera + "message", camera + "message", site, " ", DQ(0), 0.13, {1, 0.85, 0.2, 1});
            sim.add_text(camera + "race", camera + "race", site, " ", DQ(0), 0.032);
            sim.add_text(camera + "speed", camera + "speed", site, " ", DQ(0), 0.045);
            sim.add_text(camera + "turbo", camera + "turbo", site, " ", DQ(0), 0.026, {1, 0.6, 0.15, 1});
        }
        for (const std::string side : {"kart_left_skid", "kart_right_skid"})
        {
            sim.add_smoke(side, side, Simulator::TRAIL_SOURCE::SITE, 0, 0.2, 1.3, {0.88, 0.87, 0.85});
            sim.add_pen(side, side, Simulator::TRAIL_SOURCE::SITE, {0.05, 0.05, 0.06, 0.75}, 0.17, 0.3);  // the marks on the road
            sim.set_pen_enabled(side, false);
        }
        for (const std::string side : {"kart_left_exhaust", "kart_right_exhaust"})
            sim.add_flame(side, side, Simulator::TRAIL_SOURCE::SITE, 0, 0.17);
        choose_camera(sim);
        restart();
        if (!sound_)
            return;
        try
        {
            speaker_ = std::make_unique<Speaker>();
        }
        catch (const std::exception& e)
        {
            sim.log_message(std::string("The race is silent. ") + e.what(), Simulator::MESSAGE::WARNING);
        }
    }

    void stop(Simulator&) override { speaker_.reset(); }
    void disable_sound() { sound_ = false; }  // before add_plugin()

    void setting_changed(Simulator& sim, const std::string& name) override
    {
        if (name == "camera")
            choose_camera(sim);
    }

    void button_pressed(Simulator& sim, const std::string& name) override
    {
        if (name == "Start again")
            start_again(sim);
        else
            put_on_the_road(sim);
    }

    /// The buttons, and what the window shows: from the main thread
    void update(Simulator& sim) override
    {
        if (gamepad_->was_pressed(Gamepad::BUTTON::START))
            sim.is_simulation_running() ? sim.stop_simulation() : sim.start_simulation();
        if (gamepad_->was_pressed(Gamepad::BUTTON::NORTH))
            sim.set_plugin_setting("race", "camera", get_setting("camera").as_text() == "chase" ? "driver" : "chase");
        if (gamepad_->was_pressed(Gamepad::BUTTON::WEST))
            sim.set_plugin_setting("race", "autopilot", !get_setting("autopilot").as_bool());
        if (gamepad_->was_pressed(Gamepad::BUTTON::BACK))
            start_again(sim);

        std::unique_lock<std::mutex> lock(mutex_);
        const bool lost = lost_ || gamepad_->was_pressed(Gamepad::BUTTON::DPAD_DOWN);
        const State state = state_;
        const bool celebrate = std::exchange(celebrate_, false);
        const Events events = std::exchange(events_, Events{});
        lock.unlock();
        comment(sim, state, events, lost);
        play(sim, state, events);
        if (lost)
            put_on_the_road(sim);
        if (celebrate)
            for (const double side : {4.6, -4.6})
                sim.emit_confetti(to_dq(at(0, side, 0.6)), 1.0*k_, 1.0, 9, 0.05);

        const auto now = std::chrono::steady_clock::now();
        if (now - shown_ < std::chrono::milliseconds(40))
            return;
        shown_ = now;
        show(sim, state);
    }

    bool has_before_step() const override { return true; }

    /// It drives the kart, and moves the camera behind it
    void before_step(Simulator& sim) override
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        const double time = sim.get_simulation_time(), dt = sim.get_timestep();
        if (time < time_)  // the simulation was reset
            restart();
        if (start_ < 0)
            start_ = time;
        time_ = time;

        const DQ pose = sim.get_base_pose(KART), twist = sim.get_base_twist(KART, Simulator::REFERENCE_FRAME::BODY_FRAME);
        const Vector3d position = pose.translation().vec3();
        const Vector3d velocity = twist.D().vec3(), turn = twist.P().vec3();  // in the frame of the kart
        const Vector3d forward = (pose.P()*i_*pose.P().conj()).vec3(), up = (pose.P()*k_*pose.P().conj()).vec3();
        const double heading = std::atan2(forward.y(), forward.x()), speed = velocity.x();

        const int before = place_;
        place_ = circuit_.nearest(position.head<2>(), place_, 30);
        const double offset = (position.head<2>() - circuit_.point(place_)).dot(circuit_.left(place_));
        const bool grass = std::abs(offset) > HALF_ROAD;
        const double racing = time - start_ - COUNTDOWN;  // s since the green light
        count_laps(before, racing);

        // What the driver wants
        Command command;
        const double slip_angle = speed > 1 ? std::atan2(velocity.y(), speed) : 0;  // of the movement, seen from the kart
        const bool alone = get_setting("autopilot").as_bool() || !gamepad_->is_connected();
        if (alone)
            command = autopilot(position.head<2>(), heading + slip_angle, velocity.head<2>().norm());
        else
        {
            const auto pressed = [this](const Gamepad::BUTTON& button) { return gamepad_->is_pressed(button) ? 1.0 : 0.0; };
            command.throttle = std::max(gamepad_->get_axis(Gamepad::AXIS::RIGHT_TRIGGER), pressed(Gamepad::BUTTON::SOUTH));
            command.brake = std::max(gamepad_->get_axis(Gamepad::AXIS::LEFT_TRIGGER), pressed(Gamepad::BUTTON::EAST));
            const double x = clamp(gamepad_->get_axis(Gamepad::AXIS::LEFT_X) + pressed(Gamepad::BUTTON::DPAD_RIGHT)
                                   - pressed(Gamepad::BUTTON::DPAD_LEFT), -1, 1);
            command.steer = -x * (0.45 + 0.55*std::abs(x));  // softer near the center
            command.drift = gamepad_->is_pressed(Gamepad::BUTTON::RIGHT_SHOULDER);
            command.turbo = gamepad_->is_pressed(Gamepad::BUTTON::LEFT_SHOULDER);
        }
        if (racing < 0)
            command = Command{0, 1, command.steer};

        // A drift starts in a curve, and fills the turbo
        if (!command.drift || speed < 4.5 || grass || racing < 0 || hit_ > 1.5)
            drift_ = 0;
        else if (drift_ == 0 && std::abs(steer_) > 0.25 && speed > 5.5)
            drift_ = steer_ > 0 ? 1 : -1;
        if (drift_ != 0 && std::abs(slip_angle) > 0.2)
            turbo_ = std::min(TURBO, turbo_ + 0.5*dt);
        const bool boost = command.turbo && turbo_ > 0 && racing > 0;
        turbo_ = std::max(0.0, turbo_ - (boost ? dt : 0));

        // The steering: the faster it goes, the less it turns, so that the wheels do not slide
        steer_ += clamp(command.steer - steer_, -5*dt, 5*dt);
        const double grip = std::atan(WHEELBASE * 12.0 / std::max(speed*speed, 1.0));
        double angle = steer_ * std::min(0.55, grip);
        double curve = std::tan(angle) / WHEELBASE;
        double turning = speed*curve;  // rad/s, how fast it has to turn
        double pull = 0;               // N, towards the inside of the curve
        if (drift_ != 0)
        {
            // The kart points to the inside of the curve, and the front wheels, to where it goes. The stick closes or opens the curve
            const double wanted = drift_ * clamp(6.8 + 3.8*drift_*steer_, 3, 10.6);  // m/s^2
            const double sideways_now = velocity.norm() * course_rate_;
            pull_ = clamp(pull_ + 9*MASS*(wanted - sideways_now)*dt, -9*MASS, 9*MASS);
            pull = pull_;
            turning = course_rate_ + 4*(slip_angle + 0.5*drift_);
            angle = clamp(std::atan2(velocity.y() + 0.6*turn.z(), speed) + 0.1*drift_, -0.6, 0.6);
            curve = std::tan(angle) / WHEELBASE;
        }
        else
            pull_ = 0;
        const auto steer_wheel = [&curve](const double& side) { return std::atan(WHEELBASE*curve / (1 - side*curve*TRACK/2)); };
        const double sideways = clamp(speed*course_rate_ / 11.0, -1, 1);  // how hard the curve is
        Eigen::VectorXd targets(6);
        targets << steer_wheel(1), steer_wheel(-1), 4*angle, -0.10*sideways, -0.16*sideways, clamp(drift_ != 0 ? 1.1*slip_angle : 1.6*angle, -0.6, 0.6);
        sim.set_joint_target_positions({"kart_front_left_steer", "kart_front_right_steer", "kart_steering_wheel", "kart_lean",
                                        "kart_head_roll", "kart_head_turn"}, targets);

        // The engine moves the rear wheels, and also goes backwards. The brakes are in the four
        double push = command.throttle * std::min(850.0, 12500.0 / std::max(speed, 1.0));
        double brake = 1300 * command.brake;
        if (racing > 0 && command.brake > 0 && speed < 0.5)  // backwards
        {
            push = -450 * command.brake * (speed > -5 ? 1 : 0);
            brake = 0;
        }
        const Eigen::VectorXd spin = sim.get_joint_velocities(WHEELS);
        Eigen::VectorXd torques(4);
        for (int n = 0; n < 4; n++)
        {
            const bool front = n < 2;
            const double radius = front ? FRONT_RADIUS : REAR_RADIUS;
            const double hold = clamp(8*spin(n), -1, 1) * brake * (front ? 0.3 : 0.2) * radius;
            // Without locking the wheel nor making it spin more than the kart moves
            const double slip = spin(n)*radius - speed;
            torques(n) = (front ? 0 : 0.5*push*radius) - (std::abs(slip) > 0.15*std::abs(speed) + 0.6 && slip*speed < 0 ? 0 : hold);
            if (!front && slip*push > 0)
                torques(n) -= 0.5*push*radius * clamp((std::abs(slip) - 0.8) / 1.5, 0, 1);
            if (!front && drift_ != 0)  // they spin, so that they lose their grip
                torques(n) = clamp(25*((0.7*speed + command.throttle*(6 + 0.3*speed))/radius - spin(n)), -260, 260);
        }
        sim.set_joint_target_forces(WHEELS, torques);

        // The air, the grass, and some help to turn as the wheels say
        const double drag = 2.2*velocity.norm() + (grass ? 0.8*MASS : 0);
        const double strength = drift_ != 0 ? 1400 : 260;
        const double help = clamp(0.5*strength*(drift_ != 0 ? 1 : 2)*(turning - turn.z()), -strength, strength) * (up.z() > 0.7 ? 1 : 0);
        Vector3d force = -drag*Vector3d(velocity.x(), velocity.y(), 0);
        force += pull*Vector3d(-std::sin(slip_angle), std::cos(slip_angle), 0);
        if (drift_ != 0)  // so that it does not lose much speed
            force += 1000*command.throttle*clamp((13 - speed)/2, 0, 1)*Vector3d(std::cos(slip_angle), std::sin(slip_angle), 0);
        if (boost)
            force += 1000*Vector3d(std::cos(slip_angle), std::sin(slip_angle), 0);
        sim.set_external_wrench(KART, to_dq(force) + E_*(help*k_));

        // The hits and the ground, in the hands
        const Vector3d world_velocity = (pose.P()*to_dq(velocity)*pose.P().conj()).vec3();
        const double hit = (world_velocity - last_velocity_).head<2>().norm();
        const double rate = speed > 2 ? (last_velocity_.x()*world_velocity.y() - last_velocity_.y()*world_velocity.x()) / (world_velocity.squaredNorm()*dt) : 0;
        course_rate_ += (clamp(rate, -5, 5) - course_rate_) * dt / 0.06;
        last_velocity_ = world_velocity;
        if (!alone && racing > 0.1)
        {
            if (hit > 0.1)
                gamepad_->rumble(clamp(2*hit, 0.3, 1), 0.2);
            else if ((drift_ != 0 || boost) && std::fmod(time, 0.1) < dt)
                gamepad_->rumble(boost ? 0.45 : 0.3, 0.12);
            else if (speed > 2 && std::abs(offset) > 3.9 && std::fmod(time, 0.1) < dt)
                gamepad_->rumble(grass ? 0.25 : 0.4, 0.1);
        }
        hit_ = std::max(hit_ - 20*dt*hit_, 0.0) + (hit > 0.05 ? hit : 0);  // m/s, in the last instants
        on_grass_ = grass && std::abs(speed) > 1 ? on_grass_ + dt : 0;
        const bool backwards = forward.head<2>().dot(circuit_.direction(place_)) < -0.3 && speed > 1.5;
        wrong_way_ = backwards ? wrong_way_ + dt : 0;
        events_.hit |= racing > 0.1 && hit_ > 1.5;
        events_.strength = std::max(events_.strength, hit_);
        events_.grass |= on_grass_ > 1.2;
        events_.wrong_way |= wrong_way_ > 1;
        const double slide = drift_ != 0 ? 0.9 : grass ? clamp(std::abs(speed) / 20, 0, 0.5) : clamp((std::abs(velocity.y()) - 0.9) / 2, 0, 0.6);

        // Upside down, or far from the road
        stuck_ = up.z() < 0.4 ? stuck_ + dt : 0;
        if (stuck_ > 1.2 || std::abs(offset) > 16 || position.z() < -1)
            lost_ = true;

        // The camera is a body, so that it moves with each step, as the kart
        const double wanted = heading + (drift_ != 0 ? 0.6 : 0.25)*std::atan2(velocity.y(), std::max(std::abs(speed), 3.0));
        if (jump_)
            camera_heading_ = wanted;
        camera_heading_ += std::remainder(wanted - camera_heading_, 2*M_PI) * std::min(1.0, dt / 0.22);
        camera_speed_ = jump_ ? 0 : camera_speed_ + (speed - camera_speed_) * dt / 0.5;
        camera_height_ = jump_ ? position.z() : camera_height_ + (position.z() - camera_height_) * dt / 0.15;
        jump_ = false;
        const Vector3d back(std::cos(camera_heading_), std::sin(camera_heading_), 0), ground(position.x(), position.y(), camera_height_);
        const Vector3d eye = ground - (3.3 + 0.055*std::max(0.0, camera_speed_))*back + Vector3d(0, 0, 1.75);
        sim.set_body_pose("chase", SceneBuilder::look_at(to_dq(eye), to_dq(ground + 2.0*back + Vector3d(0, 0, 0.75))));

        state_.position = position.head<2>();
        state_.speed = speed;
        state_.racing = racing;
        state_.alone = alone;
        state_.slide = slide;
        state_.drift = drift_ != 0 && std::abs(slip_angle) > 0.15;
        state_.grass = grass;
        state_.boost = boost;
        state_.turbo = turbo_;
        state_.throttle = racing < 0 ? 0.0 : command.throttle;
    }

    /// For the tests
    int get_laps() const { const std::lock_guard<std::mutex> lock(mutex_); return state_.lap - 1; }

private:
    struct Command
    {
        double throttle = 0, brake = 0;  // from 0 to 1
        double steer = 0;                // from -1 to 1 (to the left)
        bool drift = false, turbo = false;
    };
    struct State
    {
        Vector2d position{0, 0};
        double speed = 0, racing = -COUNTDOWN, lap_time = 0, slide = 0, turbo = 1, throttle = 0;
        int lap = 1;
        std::optional<double> last, best;
        bool alone = true, drift = false, boost = false, grass = false;
    };
    struct Events  // since the last update()
    {
        bool lap = false, hit = false, grass = false, wrong_way = false;
        double strength = 0;  // m/s, of the hits
        std::optional<double> previous_best;
    };
    const std::vector<std::string> WHEELS{"kart_front_left_wheel", "kart_front_right_wheel", "kart_rear_left_wheel", "kart_rear_right_wheel"};
    const Eigen::Vector4d OFF{0.22, 0.22, 0.24, 1}, RED{1, 0.12, 0.08, 1}, GREEN{0.15, 1, 0.3, 1};

    const Circuit circuit_;
    const std::shared_ptr<Gamepad> gamepad_;
    mutable std::mutex mutex_;  // of what follows, which before_step() uses from the thread of the physics
    State state_;
    double time_ = 0, start_ = -1, lap_start_ = 0;  // s
    int place_ = 0, progress_ = 0;  // the point of the circuit, and those since the line
    double steer_ = 0, stuck_ = 0, hit_ = 0, on_grass_ = 0, wrong_way_ = 0;
    int drift_ = 0;               // 1 to the left, -1 to the right
    double turbo_ = 1;            // s that it has left
    double course_rate_ = 0, pull_ = 0;  // how fast its direction changes, in rad/s, and the help of a drift, in N
    Events events_;
    double camera_heading_ = 0, camera_speed_ = 0, camera_height_ = 0;
    Vector3d last_velocity_{0, 0, 0};
    bool jump_ = true, lost_ = false, celebrate_ = false;

    // Only of the main thread
    std::chrono::steady_clock::time_point shown_{};
    std::string lights_;
    bool sound_ = true;
    std::unique_ptr<Speaker> speaker_;
    int beeps_ = 0;
    double last_strength_ = 0;
    std::optional<bool> alone_;  // who was driving
    std::map<std::string, std::chrono::steady_clock::time_point> said_;

    static std::string lamp(const int& n) { return "lamp_" + std::to_string(n); }

    Vector3d at(const int& i, const double& left, const double& height) const
    {
        const Vector2d p = circuit_.point(i) + left*circuit_.left(i);
        return {p.x(), p.y(), height};
    }

    void restart()
    {
        const auto best = state_.best;  // it stays
        state_ = State{};
        state_.best = best;
        time_ = 0;
        start_ = -1;
        lap_start_ = steer_ = stuck_ = hit_ = on_grass_ = wrong_way_ = course_rate_ = pull_ = 0;
        drift_ = 0;
        turbo_ = 1;
        events_ = Events{};
        place_ = progress_ = -8;  // where the kart waits, before the line
        jump_ = true;
        lost_ = false;
    }

    void start_again(Simulator& sim)
    {
        sim.reset_simulation();
        const std::lock_guard<std::mutex> lock(mutex_);
        restart();
    }

    void put_on_the_road(Simulator& sim)
    {
        std::unique_lock<std::mutex> lock(mutex_);
        const int place = place_;
        lost_ = false;
        stuck_ = 0;
        lock.unlock();
        const Vector2d d = circuit_.direction(place);
        const double angle = std::atan2(d.y(), d.x());
        const DQ r = std::cos(angle/2) + k_*std::sin(angle/2);
        sim.set_base_pose(KART, r + 0.5*E_*to_dq(at(place, 0, 0.05))*r);
        sim.set_base_twist(KART, DQ(0));
        lock.lock();
        jump_ = true;
    }

    void count_laps(const int& before, const double& racing)
    {
        progress_ += place_ - before;
        place_ = ((place_ % circuit_.size()) + circuit_.size()) % circuit_.size();
        if (racing < 0)
            return;
        state_.lap_time = racing - lap_start_;
        if (progress_ >= state_.lap * circuit_.size())
        {
            state_.last = state_.lap_time;
            celebrate_ = true;
            events_.lap = true;
            events_.previous_best = state_.best;
            if (!state_.best || *state_.last < *state_.best)
                state_.best = state_.last;
            state_.lap++;
            lap_start_ = racing;
        }
    }

    /// It aims at a point ahead, nearer to the inside of the curves, and brakes before them
    Command autopilot(const Vector2d& position, const double& course, const double& speed) const
    {
        const auto line = [this](const int& i)
        {
            double curve = 0;
            for (int n = -12; n <= 12; n += 3)
                curve += circuit_.curvature(i + n) / 9;
            return Vector2d(circuit_.point(i) + clamp(26*curve, -2.6, 2.6)*circuit_.left(i));
        };
        const int ahead = static_cast<int>((2.2 + 0.32*std::abs(speed)) / SAMPLE);
        const Vector2d aim = line(place_ + ahead) - position;
        const double error = std::remainder(std::atan2(aim.y(), aim.x()) - course, 2*M_PI);
        const double angle = std::atan(2*WHEELBASE*std::sin(error) / aim.norm());
        const double most = std::min(0.55, std::atan(WHEELBASE * 12.0 / std::max(speed*speed, 1.0)));

        double fastest = 30;
        for (int n = 0; n < 60; n += 2)
        {
            const double there = std::sqrt(9.5 / std::max(std::abs(circuit_.curvature(place_ + n)), 0.01));
            fastest = std::min(fastest, std::sqrt(there*there + 2*5.5*n*SAMPLE));
        }
        Command command;
        command.steer = clamp(angle / most, -1, 1);
        command.throttle = clamp(0.7*(fastest - speed), 0, 1);
        command.brake = speed > 2 ? clamp(0.5*(speed - fastest - 0.3), 0, 1) : 0;

        double curve = 0, later = 0;  // of the road, near and in what follows
        for (int n = 0; n < 10; n += 2)
            curve += circuit_.curvature(place_ + n) / 5;
        for (int n = 0; n < 60; n += 3)
            later = std::max(later, std::abs(circuit_.curvature(place_ + n)));
        command.drift = std::abs(curve) > (drift_ != 0 ? 0.045 : 0.065) && curve*(drift_ != 0 ? drift_ : command.steer) > 0;
        if (drift_ != 0)  // as the stick closes or opens the curve
            command.steer = drift_ * clamp((drift_*speed*speed*std::tan(angle)/WHEELBASE - 6.8) / 3.8, -1, 1);
        command.turbo = later < 0.035 && speed > 7 && speed < fastest - 0.5;
        return command;
    }

    void play(const Simulator& sim, const State& state, const Events& events)
    {
        if (!speaker_)
            return;
        KartSound sound;
        sound.speed = state.speed;
        sound.throttle = state.boost ? 1 : state.throttle;
        sound.skid = state.drift ? 1 : state.grass ? 0 : clamp(1.5*state.slide, 0, 0.6);
        sound.grass = state.grass ? clamp(std::abs(state.speed) / 9, 0, 1) : 0;
        sound.turbo = state.boost ? 1 : 0;
        sound.volume = sim.is_simulation_running() ? get_setting("volume").as_double() : 0;
        speaker_->set(sound);

        if (events.strength > 0.6 && events.strength > 1.3*last_strength_)  // not again while it lasts
            speaker_->hit(clamp(events.strength / 5, 0.15, 1));
        last_strength_ = events.strength > 0.3 ? std::max(last_strength_, events.strength) : 0;

        const int beeps = state.racing < 0 ? static_cast<int>(COUNTDOWN + state.racing) + 1 : 4;  // one for each light, and that of GO!
        if (beeps != beeps_ && sim.is_simulation_running())
        {
            if (beeps < 4 || beeps_ == 3)
                speaker_->beep({beeps < 4 ? 440.0 : 880.0}, beeps < 4 ? 0.18 : 0.6);
            beeps_ = beeps;
        }
        if (events.lap)
            speaker_->beep(state.last == state.best ? std::vector<double>{523.25, 659.25, 783.99, 1046.5, 783.99, 1046.5}
                                                    : std::vector<double>{523.25, 783.99}, 0.11);
    }

    /// What Cappy says about the race
    void comment(Simulator& sim, const State& state, const Events& events, const bool& lost)
    {
        using CAPPY = Simulator::CAPPY;
        const auto say = [&](const std::string& text, const CAPPY& cappy = CAPPY::TIPS)
        { sim.show_assistant_message(text, cappy == CAPPY::WARNING ? Simulator::MESSAGE::WARNING : Simulator::MESSAGE::INFO, cappy); };
        const auto say_sometimes = [&](const std::string& about, const std::string& text, const CAPPY& cappy)
        {
            const auto now = std::chrono::steady_clock::now();
            if (const auto last = said_.find(about); last != said_.end() && now - last->second < std::chrono::seconds(20))
                return;
            said_[about] = now;
            say(text, cappy);
        };

        if (state.drift && !state.alone)
            said_.emplace("drift", std::chrono::steady_clock::now());  // who already does it does not need the tip
        if (sim.is_simulation_running() && alone_ != state.alone && state.racing > -COUNTDOWN)
        {
            alone_ = state.alone;
            if (!state.alone)
                say("You drive! Right trigger to go, left trigger to brake, and the left stick to turn.");
            else if (gamepad_->is_connected())
                say("My cousin drives now. Press WEST (X, or the square) to drive again.", CAPPY::COFFEE);
            else
                say("There is no gamepad, so my cousin drives. Connect one, and race!", CAPPY::COFFEE);
        }
        else if (events.lap && state.last)
        {
            char text[128];
            const double change = events.previous_best ? *state.last - *events.previous_best : 0;
            if (!events.previous_best)
                std::snprintf(text, sizeof(text), "The first lap: %s. Now, a faster one!", to_time(*state.last).c_str());
            else if (change < 0)
                std::snprintf(text, sizeof(text), "The best lap: %s! It is %.2f s faster.", to_time(*state.last).c_str(), -change);
            else
                std::snprintf(text, sizeof(text), "%s: %.2f s more than the best lap. Brake before the curves, not in them.", to_time(*state.last).c_str(), change);
            say(text, change > 0 ? CAPPY::NOTES : CAPPY::CELEBRATING);
        }
        else if (lost)
            say_sometimes("lost", "Back to the road!", CAPPY::NOTES);
        else if (state.alone)
            return;
        else if (events.wrong_way)
            say_sometimes("way", "Wrong way! Turn around.", CAPPY::WARNING);
        else if (events.hit)
            say_sometimes("hit", "Ouch! My third law: you push the tires, and the tires push you.", CAPPY::NEWTON);
        else if (state.turbo > 0.98*TURBO)
            say_sometimes("full", "The turbo is full! Use it with the left shoulder: LB, or L1.", CAPPY::CELEBRATING);
        else if (state.racing > 6 && said_.count("drift") == 0)
            say_sometimes("drift", "Hold the right shoulder in a curve, RB or R1, to drift. It fills the turbo!", CAPPY::TIPS);
        else if (events.grass)
            say_sometimes("grass", "The grass is delicious, but slow.", CAPPY::TIPS);
    }

    void choose_camera(Simulator& sim)
    {
        sim.set_view_camera(get_setting("camera").as_text() == "chase" ? "chase" : "kart_driver");
    }

    void show(Simulator& sim, const State& state)
    {
        // The lights, one each second, and all of them green
        const int on = state.racing < 0 ? static_cast<int>(COUNTDOWN + state.racing) + 1 : 3;
        const std::string lights = state.racing < 0 ? std::string(static_cast<std::size_t>(clamp(on, 0, 3)), 'r') : "ggg";
        if (lights != lights_)
            for (int n = 0; n < 3; n++)
                sim.set_zone_color(lamp(n), n >= static_cast<int>(lights.size()) ? OFF : lights[0] == 'r' ? RED : GREEN);
        lights_ = lights;

        std::string message = " ";
        if (state.racing < 0)
            message = std::to_string(static_cast<int>(clamp(std::ceil(-state.racing), 1, 3)));
        else if (state.racing < 1)
            message = "GO!";
        else if (state.last && state.lap_time < 2.5)
            message = to_time(*state.last);
        const std::string race = "LAP " + std::to_string(state.lap) + "    " + to_time(state.lap_time)
                                 + (state.best ? "    BEST " + to_time(*state.best) : "");
        const std::string speed = std::to_string(static_cast<int>(std::round(3.6*std::abs(state.speed)))) + " km/h";
        for (const std::string camera : {"chase_", "kart_driver_"})
        {
            sim.set_text(camera + "message", message);
            sim.set_text(camera + "race", race);
            sim.set_text(camera + "speed", speed);
            std::string bar = "TURBO  ";
            for (int n = 0; n < 20; n++)
                bar += n < std::lround(20*state.turbo/TURBO) ? "|" : ".";
            sim.set_text(camera + "turbo", bar);
            for (const std::string text : {"message", "race", "speed", "turbo"})
                sim.set_text_visible(camera + text, (camera == "chase_") == (get_setting("camera").as_text() == "chase"));
        }
        for (const std::string side : {"kart_left_skid", "kart_right_skid"})
        {
            sim.set_smoke_intensity(side, state.slide);
            sim.set_pen_enabled(side, state.drift && !state.grass);
        }
        for (const std::string side : {"kart_left_exhaust", "kart_right_exhaust"})
            sim.set_flame_intensity(side, state.boost ? 1 : 0);

        show_drawing("circuit", draw(state), "Where the kart is");
        show_value("driver", state.alone ? "the capybara" : "you", "Without a gamepad, the capybara drives alone");
        show_value("lap", state.lap);
        show_value("time", to_time(state.lap_time), "Of this lap");
        show_value("last lap", state.last ? to_time(*state.last) : "-");
        show_value("best lap", state.best ? to_time(*state.best) : "-");
        show_value("speed", speed);
        show_value("turbo", std::to_string(std::lround(100*state.turbo/TURBO)) + " %", "The drifts fill it");
    }

    PluginDrawing draw(const State& state) const
    {
        Vector2d low = circuit_.point(0), high = low;
        for (int n = 0; n < circuit_.size(); n++)
        {
            low = low.cwiseMin(circuit_.point(n));
            high = high.cwiseMax(circuit_.point(n));
        }
        const double margin = 9;
        PluginDrawing drawing(high.x() - low.x() + 2*margin, high.y() - low.y() + 2*margin);
        const auto to_map = [&](const Vector2d& p) { return Vector2d(p.x() - low.x() + margin, high.y() - p.y() + margin); };
        for (const double side : {3.0, -3.0})
            for (int n = 0; n < circuit_.size(); n += 6)
            {
                const Vector2d a = to_map(circuit_.point(n) + side*circuit_.left(n));
                const Vector2d b = to_map(circuit_.point(std::min(n + 6, circuit_.size())) + side*circuit_.left(std::min(n + 6, circuit_.size())));
                drawing.add_line(a.x(), a.y(), b.x(), b.y(), PluginDrawing::COLOR::DIM);
            }
        const Vector2d a = to_map(circuit_.point(0) + 4.5*circuit_.left(0)), b = to_map(circuit_.point(0) - 4.5*circuit_.left(0));
        drawing.add_line(a.x(), a.y(), b.x(), b.y(), PluginDrawing::COLOR::TEXT);
        const Vector2d kart = to_map(state.position);
        drawing.add_circle(clamp(kart.x(), 3, drawing.get_width() - 3), clamp(kart.y(), 3, drawing.get_height() - 3), 3, PluginDrawing::COLOR::RED, true);
        return drawing;
    }
};

}  // namespace

int main(int argc, char* argv[])
{
    const std::string folder = CAPY_KART_MODELS;
    const auto gamepad = std::make_shared<Gamepad>();
    const auto race = std::make_shared<Race>(Circuit(folder + "/circuit.csv"), gamepad);

    if (argc > 1 && std::string(argv[1]) == "--test")  // the capybara drives a lap, without a window
    {
        Simulator sim(Simulator::DISPLAY::HEADLESS);
        sim.load_model(folder + "/capy_kart.xml");
        race->disable_sound();
        sim.add_plugin("race", race);
        while (race->get_laps() < 2 && sim.get_simulation_time() < 120)
        {
            sim.trigger_next_simulation_step();
            if (static_cast<int>(sim.get_simulation_time() / 0.002) % 20 == 0)
                sim.should_close_window();
        }
        std::cout << "Two laps: " << (race->get_laps() == 2 ? "OK" : "FAILED") << " in " << sim.get_simulation_time() << " s" << std::endl;
        return race->get_laps() == 2 ? 0 : 1;
    }

    Simulator sim(Simulator::DISPLAY::WINDOW, "Capy Kart");
    sim.set_window_maximized(true);
    sim.load_model(folder + "/capy_kart.xml");
    sim.add_plugin("race", race);
    sim.add_plugin("gamepad", gamepad);
    using PANEL = Simulator::PANEL;  // the race needs only the Plugins panel. The menu View has the others
    for (const PANEL panel : {PANEL::SCENE, PANEL::PROPERTIES, PANEL::JOINTS, PANEL::SENSORS, PANEL::VISUALIZATION, PANEL::PROFILER, PANEL::PLOTS,
                              PANEL::MESSAGES, PANEL::NAVIGATION_GIZMO, PANEL::TOOLS, PANEL::VIEW_MODES})
        sim.set_panel_visible(panel, false);
    sim.set_panel_visible(PANEL::ASSISTANT, true);  // Cappy comments the race
    std::cout << "Right trigger or south: go. Left trigger or east: brake, and backwards. Left stick: turn.\n"
                 "Right shoulder, in a curve: drift, which fills the turbo. Left shoulder: turbo.\n"
                 "North: the other camera. West: the capybara drives alone. Down: back to the road.\n"
                 "Back: start again. Start: pause." << std::endl;
    sim.start_simulation();
    while (!sim.should_close_window())
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
}
