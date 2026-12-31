/**
SPDX-License-Identifier: LGPL-3.0-or-later
Copyright (C) 2026 Juan Jose Quiroz Omana

This file is part of mujoco_stage_plugins: https://github.com/juanjqo/mujoco_stage_plugins
*/

#include <mujoco_stage_plugins/Gamepad.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>
#include <stdexcept>
#include <utility>
#include <mujoco_stage/PluginItem.h>
#include <mujoco_stage/Simulator.h>
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>

using mujoco_stage::PluginDrawing;
using mujoco_stage::Simulator;

namespace mujoco_stage_plugins
{

namespace
{
using Clock = std::chrono::steady_clock;
using BUTTON = Gamepad::BUTTON;
using AXIS = Gamepad::AXIS;

// In the order of BUTTON and AXIS, which is that of SDL
constexpr std::array<const char*, 21> BUTTONS = {
    "south", "east", "west", "north", "back", "guide", "start", "left_stick", "right_stick", "left_shoulder", "right_shoulder",
    "dpad_up", "dpad_down", "dpad_left", "dpad_right", "misc", "right_paddle_1", "left_paddle_1", "right_paddle_2",
    "left_paddle_2", "touchpad"};
constexpr std::size_t AXES = 6;
static_assert(SDL_GAMEPAD_BUTTON_NORTH == int(BUTTON::NORTH) && SDL_GAMEPAD_BUTTON_DPAD_RIGHT == int(BUTTON::DPAD_RIGHT)
              && SDL_GAMEPAD_BUTTON_TOUCHPAD == int(BUTTON::TOUCHPAD) && SDL_GAMEPAD_AXIS_RIGHT_TRIGGER == int(AXIS::RIGHT_TRIGGER));

// What moves the joints in the mode joints: each one goes from -1 to 1
constexpr std::array<std::pair<const char*, const char*>, 8> CONTROLS = {{
    {"left_y", "Joint of the left stick, up and down"},
    {"left_x", "Joint of the left stick, right and left"},
    {"right_y", "Joint of the right stick, up and down"},
    {"right_x", "Joint of the right stick, right and left"},
    {"triggers", "Joint of the triggers: the right one, and the left one backwards"},
    {"shoulders", "Joint of the buttons above the triggers: the right one, and the left one backwards"},
    {"dpad_y", "Joint of the directional pad, up and down"},
    {"dpad_x", "Joint of the directional pad, right and left"}}};

struct State
{
    bool connected = false;
    std::array<bool, BUTTONS.size()> buttons{};
    std::array<double, AXES> axes{};  // up and right are positive

    bool pressed(const BUTTON& button) const { return buttons[static_cast<std::size_t>(button)]; }
    double axis(const AXIS& axis) const { return axes[static_cast<std::size_t>(axis)]; }
    double pair(const BUTTON& positive, const BUTTON& negative) const { return double(pressed(positive)) - double(pressed(negative)); }
};

/// What the Plugins panel shows: the gamepad seen from above, with what is pressed in color
PluginDrawing drawing_of(const State& state, const double& dead_zone)
{
    using COLOR = PluginDrawing::COLOR;
    PluginDrawing drawing(160, 100);
    const COLOR line = state.connected ? COLOR::TEXT : COLOR::DIM;
    const auto fill = [&](const BUTTON& button) { return state.pressed(button) ? COLOR::ACCENT : COLOR::DIM; };
    const auto box = [&](const double& x, const double& y, const double& width, const double& height, const double& rounding, const BUTTON& button) {
        drawing.add_rectangle(x, y, width, height, fill(button), state.pressed(button), rounding);
    };
    const auto round = [&](const double& x, const double& y, const double& radius, const BUTTON& button) {
        drawing.add_circle(x, y, radius, fill(button), state.pressed(button));
    };

    // The triggers fill from below, and the buttons under them
    for (const bool right : {false, true})
    {
        const double x = right ? 112 : 24, value = std::clamp(state.axis(right ? AXIS::RIGHT_TRIGGER : AXIS::LEFT_TRIGGER), 0.0, 1.0);
        drawing.add_rectangle(x, 1 + 11*(1 - value), 24, 11*value, COLOR::ACCENT, true, 1);
        drawing.add_rectangle(x, 1, 24, 11, COLOR::DIM, false, 3);
        box(x - 2, 14, 28, 5, 2, right ? BUTTON::RIGHT_SHOULDER : BUTTON::LEFT_SHOULDER);
    }
    drawing.add_rectangle(8, 22, 144, 62, line, false, 28);

    // The sticks move, and are filled when they are pressed
    const auto stick = [&](const double& x, const double& y, const AXIS& right, const AXIS& up, const BUTTON& button) {
        const double dx = state.axis(right), dy = -state.axis(up);
        const bool moved = std::abs(dx) > dead_zone || std::abs(dy) > dead_zone;
        drawing.add_circle(x, y, 11, COLOR::DIM);
        drawing.add_circle(x + 5*dx, y + 5*dy, 6.5, moved || state.pressed(button) ? COLOR::ACCENT : line, state.pressed(button));
    };
    stick(34, 42, AXIS::LEFT_X, AXIS::LEFT_Y, BUTTON::LEFT_STICK);
    stick(101, 66, AXIS::RIGHT_X, AXIS::RIGHT_Y, BUTTON::RIGHT_STICK);

    box(55.5, 55, 7, 7, 1, BUTTON::DPAD_UP);
    box(55.5, 71, 7, 7, 1, BUTTON::DPAD_DOWN);
    box(47.5, 63, 7, 7, 1, BUTTON::DPAD_LEFT);
    box(63.5, 63, 7, 7, 1, BUTTON::DPAD_RIGHT);

    round(126, 51, 4.5, BUTTON::SOUTH);
    round(135, 42, 4.5, BUTTON::EAST);
    round(117, 42, 4.5, BUTTON::WEST);
    round(126, 33, 4.5, BUTTON::NORTH);

    box(62, 39, 8, 4, 2, BUTTON::BACK);
    round(80, 34, 4, BUTTON::GUIDE);
    box(90, 39, 8, 4, 2, BUTTON::START);
    box(74, 46, 12, 5, 1, BUTTON::TOUCHPAD);
    box(76, 55, 8, 3, 1.5, BUTTON::MISC);

    // Those that are behind
    box(24, 88, 14, 5, 2, BUTTON::LEFT_PADDLE_1);
    box(40, 88, 14, 5, 2, BUTTON::LEFT_PADDLE_2);
    box(106, 88, 14, 5, 2, BUTTON::RIGHT_PADDLE_2);
    box(122, 88, 14, 5, 2, BUTTON::RIGHT_PADDLE_1);
    return drawing;
}

// The only code that uses SDL. In the main thread. The window and its events are those of mujoco_stage
class Controller
{
public:
    Controller() : owns_events_(!SDL_WasInit(SDL_INIT_EVENTS))
    {
        SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");  // Ctrl+C still ends the program
        SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
        if (!SDL_InitSubSystem(SDL_INIT_GAMEPAD))
            throw std::runtime_error(std::string("Cannot start the gamepad: ") + SDL_GetError());
    }

    ~Controller()
    {
        close();
        SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
    }

    Controller(const Controller&) = delete;
    Controller& operator=(const Controller&) = delete;

    void update()
    {
        SDL_PumpEvents();  // on Linux, the gamepads that are plugged in later are only found here
        SDL_UpdateGamepads();
        const Uint32 last = SDL_EVENT_FINGER_DOWN - 1, first = SDL_EVENT_JOYSTICK_AXIS_MOTION;
        if (owns_events_)
            SDL_FlushEvents(first, last);  // nobody else reads them
    }

    bool connected() const
    {
        return pad_ && SDL_GamepadConnected(pad_);
    }

    bool open()
    {
        close();
        int count = 0;
        SDL_JoystickID* ids = SDL_GetGamepads(&count);
        for (int i = 0; i < count && !pad_; i++)
            pad_ = SDL_OpenGamepad(ids[i]);
        SDL_free(ids);
        return pad_ != nullptr;
    }

    std::string name() const
    {
        const char* name = SDL_GetGamepadName(pad_);
        return name ? name : "Gamepad";
    }

    State read() const
    {
        State state;
        state.connected = true;
        for (std::size_t i = 0; i < BUTTONS.size(); i++)
            state.buttons[i] = SDL_GetGamepadButton(pad_, static_cast<SDL_GamepadButton>(i));
        for (std::size_t i = 0; i < AXES; i++)
        {
            const double value = SDL_GetGamepadAxis(pad_, static_cast<SDL_GamepadAxis>(i));
            const bool down = i == static_cast<std::size_t>(AXIS::LEFT_Y) || i == static_cast<std::size_t>(AXIS::RIGHT_Y);
            state.axes[i] = std::clamp((down ? -value : value) / 32767, -1.0, 1.0);
        }
        return state;
    }

    void rumble(const double& strength, const double& seconds) const
    {
        const auto level = static_cast<Uint16>(65535 * strength);
        const auto milliseconds = static_cast<Uint32>(1000 * seconds);
        SDL_RumbleGamepad(pad_, level, level, milliseconds);
    }

private:
    void close()
    {
        if (!pad_)
            return;
        SDL_CloseGamepad(pad_);
        pad_ = nullptr;
    }

    const bool owns_events_;
    SDL_Gamepad* pad_ = nullptr;
};
}  // namespace

class Gamepad::Impl
{
public:
    //---- Main thread
    std::unique_ptr<Controller> controller_;
    Clock::time_point retry_, start_;
    bool told_missing_ = false;

    //---- With mutex_, which is not held while calling the simulator nor SDL
    mutable std::mutex mutex_;
    State state_;
    Clock::time_point time_;  // of state_
    std::string name_;
    std::array<bool, BUTTONS.size()> presses_{};  // since was_pressed()
    double dead_zone_ = 0;
    double strength_ = 0, seconds_ = 0;  // of the next vibration

    /// What the gamepad has now: nothing if nobody updates it
    State state() const
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        if (!state_.connected || Clock::now() - time_ > std::chrono::milliseconds(250))
            return State();
        State state = state_;
        for (double& value : state.axes)
            value = std::copysign(std::max(0.0, std::abs(value) - dead_zone_) / (1 - dead_zone_), value);
        return state;
    }

    void rumble(const double& strength, const double& seconds)
    {
        const std::lock_guard<std::mutex> lock(mutex_);
        strength_ = std::max(strength_, strength);
        seconds_ = std::max(seconds_, seconds);
    }

    //---- What it moves. In before_step(), or when it is not called
    struct Joint
    {
        std::string name;
        std::size_t control;  // in CONTROLS, or the wheel: right and left
        bool takes_velocity;
        bool moving = false;
        bool has_target = false;
        double target = 0;
    };
    std::vector<Joint> joints_;
    bool drive_ = false, rumble_ = false;
    int brake_ = -1;
    double speed_ = 0, min_force_ = 0;
    std::map<std::pair<std::string, std::string>, double> touches_;
    double quiet_until_ = 0, last_time_ = -1;

    void release(Simulator& sim)
    {
        for (Joint& joint : joints_)
            move(sim, joint, 0, 0);
    }

    void configure(Simulator& sim, const Gamepad& gamepad)
    {
        joints_.clear();
        touches_.clear();
        last_time_ = -1;
        {
            const std::lock_guard<std::mutex> lock(mutex_);
            dead_zone_ = gamepad.get_setting("dead_zone").as_double();
        }
        speed_ = gamepad.get_setting("speed").as_double();
        rumble_ = gamepad.get_setting("rumble").as_bool();
        min_force_ = gamepad.get_setting("min_force").as_double();
        const std::string brake = gamepad.get_setting("brake").as_text(), mode = gamepad.get_setting("mode").as_text();
        const auto button = std::find(BUTTONS.begin(), BUTTONS.end(), brake);
        brake_ = button == BUTTONS.end() ? -1 : static_cast<int>(button - BUTTONS.begin());
        if (mode == "read")
            return;
        drive_ = mode == "drive";
        const auto names = sim.get_joint_names(true);
        std::vector<Joint> joints;
        for (std::size_t i = 0; i < (drive_ ? 2 : CONTROLS.size()); i++)
        {
            const std::string setting = drive_ ? (i == 0 ? "right_wheel" : "left_wheel") : CONTROLS[i].first;
            const std::string name = gamepad.get_setting(setting).as_text();
            if (name.empty() && !drive_)
                continue;
            std::string problem;
            if (std::find(names.begin(), names.end(), name) == names.end())
                problem = "there is no joint \"" + name + "\"";
            else if (std::any_of(joints.begin(), joints.end(), [&](const Joint& joint) { return joint.name == name; }))
                problem = "the joint \"" + name + "\" is already used";
            else
            {
                const auto actuator = sim.get_joint_actuator(name);
                if (actuator != Simulator::JOINT_ACTUATOR::VELOCITY && actuator != Simulator::JOINT_ACTUATOR::POSITION)
                    problem = "the joint \"" + name + "\" does not have an actuator of velocity or position";
                joints.push_back({name, i, actuator == Simulator::JOINT_ACTUATOR::VELOCITY});
            }
            if (!problem.empty())
            {
                sim.log_message("The gamepad does not move anything. In " + setting + ", " + problem + ".", Simulator::MESSAGE::WARNING);
                return;
            }
        }
        joints_ = std::move(joints);
    }

    void step(Simulator& sim)
    {
        if (joints_.empty())
            return;
        State state = this->state();
        const bool connected = state.connected;
        if (brake_ >= 0 && state.buttons[brake_])
            state = State();
        std::array<double, CONTROLS.size()> controls = {
            state.axis(AXIS::LEFT_Y), state.axis(AXIS::LEFT_X), state.axis(AXIS::RIGHT_Y), state.axis(AXIS::RIGHT_X),
            state.axis(AXIS::RIGHT_TRIGGER) - state.axis(AXIS::LEFT_TRIGGER),
            state.pair(BUTTON::RIGHT_SHOULDER, BUTTON::LEFT_SHOULDER),
            state.pair(BUTTON::DPAD_UP, BUTTON::DPAD_DOWN), state.pair(BUTTON::DPAD_RIGHT, BUTTON::DPAD_LEFT)};
        if (drive_)
        {
            // Turning right slows down the right wheel. Both are scaled together to keep the turning radius
            const double forward = controls[0], right = controls[1], scale = std::max(1.0, std::abs(forward) + std::abs(right));
            controls[0] = (forward - right) / scale;
            controls[1] = (forward + right) / scale;
        }

        const double time = sim.get_simulation_time();
        const bool restarted = last_time_ < 0 || time < last_time_;
        const double elapsed = restarted ? 0 : std::min(time - last_time_, 0.1);
        if (restarted)
        {
            touches_.clear();
            quiet_until_ = time + 0.05;
            for (Joint& joint : joints_)
                joint.moving = joint.has_target = false;
        }
        last_time_ = time;
        for (Joint& joint : joints_)
            move(sim, joint, speed_ * controls[joint.control], elapsed);
        if (rumble_ && connected)
            impacts(sim, time);
    }

private:
    // Without movement, nothing is commanded, so that another controller can move the joint
    static void move(Simulator& sim, Joint& joint, const double& velocity, const double& elapsed)
    {
        if (velocity == 0 && !joint.moving)
            return;
        joint.moving = velocity != 0;
        if (joint.takes_velocity)
        {
            sim.set_joint_target_velocities({joint.name}, Eigen::VectorXd::Constant(1, velocity));
            return;
        }
        if (velocity == 0)
            return;  // it stays where it is
        // The target moves, never far from the joint: it could be at its limit, or against something
        constexpr double lead = 0.5;
        const double position = sim.get_joint_positions({joint.name})(0);
        if (!joint.has_target || std::abs(joint.target - position) > lead)
            joint.target = position;
        joint.has_target = true;
        joint.target = std::clamp(joint.target + velocity*elapsed, position - lead, position + lead);
        sim.set_joint_target_positions({joint.name}, Eigen::VectorXd::Constant(1, joint.target));
    }

    // Not of the contacts that are there when the scene starts
    void impacts(Simulator& sim, const double& time)
    {
        // A wheel resting on the floor should not hide the impact of the bumper with a box
        double peak = 0;
        for (const auto& contact : sim.get_contacts("world"))
        {
            const std::pair<std::string, std::string> pair = std::minmax(contact.body, contact.other_body);
            const double force = contact.force.vec3().norm();
            if (force <= min_force_)
                continue;
            const auto previous = touches_.find(pair);
            if (time > quiet_until_ && (previous == touches_.end() || time - previous->second > 0.1))
                peak = std::max(peak, force);
            touches_[pair] = time;
        }
        if (peak > 0)
            rumble(std::min(1.0, std::sqrt(peak / 500)), 0.07);
    }
};

Gamepad::Gamepad() : impl_(std::make_unique<Impl>())
{
    show_drawing("drawing", drawing_of(State(), 0), "What is pressed is in color");
    show_value("gamepad", "None", "The one that is connected");
    add_button("Vibrate", "To test it");
    add_choice_setting("mode", "read", {"read", "drive", "joints"},
                       "read: it does not move anything, only your program uses it. drive: the left stick drives two wheels.\n"
                       "joints: each control moves the joint that you choose");
    add_setting("right_wheel", "right_wheel", "Joint of the right wheel, in the mode drive");
    add_setting("left_wheel", "left_wheel", "Joint of the left wheel, in the mode drive");
    for (const auto& [name, description] : CONTROLS)
        add_setting(name, "", std::string(description) + ", in the mode joints. Empty: none");
    add_number_setting("speed", 5.0, 0, 20, "Of the joints with the stick all the way (rad/s, or m/s if it slides)");
    std::vector<std::string> buttons = {"none"};
    buttons.insert(buttons.end(), BUTTONS.begin(), BUTTONS.end());
    add_choice_setting("brake", "south", buttons, "The button that stops the joints while it is pressed");
    add_number_setting("dead_zone", 0.12, 0, 0.9, "Small movements of the sticks and the triggers that are ignored");
    add_setting("rumble", true, "Vibrate when two objects hit each other, in the modes drive and joints");
    add_number_setting("min_force", 10.0, 0, 500, "Of a hit that makes it vibrate (N)");
}

Gamepad::~Gamepad() = default;

bool Gamepad::is_connected() const { return impl_->state().connected; }

std::string Gamepad::get_name() const
{
    const std::lock_guard<std::mutex> lock(impl_->mutex_);
    return impl_->name_;
}

bool Gamepad::is_pressed(const BUTTON& button) const { return impl_->state().pressed(button); }

bool Gamepad::was_pressed(const BUTTON& button)
{
    const std::lock_guard<std::mutex> lock(impl_->mutex_);
    return std::exchange(impl_->presses_[static_cast<std::size_t>(button)], false);
}

std::vector<Gamepad::BUTTON> Gamepad::get_pressed_buttons() const
{
    const State state = impl_->state();
    std::vector<BUTTON> buttons;
    for (std::size_t i = 0; i < BUTTONS.size(); i++)
        if (state.buttons[i])
            buttons.push_back(static_cast<BUTTON>(i));
    return buttons;
}

double Gamepad::get_axis(const AXIS& axis) const { return impl_->state().axis(axis); }

void Gamepad::rumble(const double& strength, const double& seconds)
{
    impl_->rumble(std::clamp(strength, 0.0, 1.0), std::clamp(seconds, 0.0, 10.0));
}

std::string Gamepad::to_string(const BUTTON& button) { return BUTTONS.at(static_cast<std::size_t>(button)); }

void Gamepad::start(Simulator& sim)
{
    impl_->controller_ = std::make_unique<Controller>();
    impl_->start_ = Clock::now();
    impl_->told_missing_ = false;
    impl_->configure(sim, *this);
}

void Gamepad::stop(Simulator& sim)
{
    impl_->release(sim);
    impl_->controller_.reset();
    const std::lock_guard<std::mutex> lock(impl_->mutex_);
    impl_->state_ = State();
    impl_->name_.clear();
}

void Gamepad::before_model_change(Simulator& sim) { impl_->release(sim); }

void Gamepad::model_changed(Simulator& sim) { impl_->configure(sim, *this); }

void Gamepad::setting_changed(Simulator& sim, const std::string&)
{
    impl_->release(sim);
    impl_->configure(sim, *this);
}

void Gamepad::update(Simulator& sim)
{
    Controller& controller = *impl_->controller_;
    controller.update();
    const auto now = Clock::now();
    const bool was_connected = impl_->state_.connected;  // only written here
    std::string name;
    if (!controller.connected() && now >= impl_->retry_)
    {
        impl_->retry_ = now + std::chrono::milliseconds(500);
        if (controller.open())
        {
            name = controller.name();
            sim.log_message("Gamepad connected: " + name + ".");
        }
        else if (!impl_->told_missing_ && now - impl_->start_ > std::chrono::seconds(2))
            sim.log_message("There is no gamepad. Connect it, and it will be used.", Simulator::MESSAGE::WARNING);
        impl_->told_missing_ = impl_->told_missing_ || !name.empty() || now - impl_->start_ > std::chrono::seconds(2);
    }
    const State state = controller.connected() ? controller.read() : State();
    if (was_connected && !state.connected)
        sim.log_message("Gamepad disconnected.");
    double strength, seconds;
    {
        const std::lock_guard<std::mutex> lock(impl_->mutex_);
        for (std::size_t i = 0; i < BUTTONS.size(); i++)
            if (was_connected && state.buttons[i] && !impl_->state_.buttons[i])
                impl_->presses_[i] = true;
        if (!name.empty() || !state.connected)
            impl_->name_ = name;
        impl_->state_ = state;
        impl_->time_ = now;
        strength = std::exchange(impl_->strength_, 0);
        seconds = std::exchange(impl_->seconds_, 0);
    }
    if (state.connected && strength > 0 && seconds > 0)
        controller.rumble(strength, seconds);
    show_drawing("drawing", drawing_of(state, get_setting("dead_zone").as_double()));
    show_value("gamepad", state.connected ? get_name() : "None");
}

void Gamepad::button_pressed(Simulator&, const std::string&) { rumble(0.7, 0.3); }

bool Gamepad::has_before_step() const { return true; }

void Gamepad::before_step(Simulator& sim) { impl_->step(sim); }

}  // namespace mujoco_stage_plugins
