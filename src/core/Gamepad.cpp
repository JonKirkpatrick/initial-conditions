#include "core/Gamepad.h"

#include <algorithm>
#include <cerrno>
#include <cmath>

#ifdef __linux__
#include <fcntl.h>
#include <linux/joystick.h>
#include <sys/ioctl.h>
#include <unistd.h>
#else
#include <SFML/Window/Joystick.hpp>
#endif

sf::Vector2f Gamepad::withoutRest(sf::Vector2f stick)
{
    constexpr float REST = 0.16f, FULL = 0.97f; // Worn sticks do not come back to the middle, or reach the rim
    const float length = std::hypot(stick.x, stick.y);
    if (length <= REST) return {};
    return stick * (std::min((length - REST) / (FULL - REST), 1.0f) / length);
}

PadState Gamepad::read()
{
    Raw raw;
    if (!readRaw(raw)) return m_last = {};

    constexpr float SLACK = 0.08f; // Share of the way of a trigger
    const auto pulled = [](float way) { return std::clamp((way - SLACK) / (1.0f - SLACK), 0.0f, 1.0f); };
    PadState now;
    now.left  = withoutRest(raw.left);
    now.right = withoutRest(raw.right);
    now.brake = pulled(raw.brake);
    now.gas   = pulled(raw.gas);
    for (std::size_t i = 0; i < raw.buttons.size(); ++i) now.buttons[i] = raw.buttons[i];

    constexpr float HALF = 0.5f;
    now.set(PadButton::LeftTrigger,  now.brake > HALF);
    now.set(PadButton::RightTrigger, now.gas > HALF);
    now.set(PadButton::LeftClick,    raw.leftClick);
    now.set(PadButton::RightClick,   raw.rightClick);
    now.set(PadButton::PadUp,    raw.cross.y < -HALF);
    now.set(PadButton::PadDown,  raw.cross.y > HALF);
    now.set(PadButton::PadLeft,  raw.cross.x < -HALF);
    now.set(PadButton::PadRight, raw.cross.x > HALF);

    // It takes more to push a stick over than to keep it there, so that it does not flicker in between
    constexpr float OVER = 0.65f, KEPT = 0.4f;
    const auto lean = [&](PadButton side, float along, float across)
    {
        now.set(side, along > (m_last.holds(side) ? KEPT : OVER) && along > std::abs(across));
    };
    lean(PadButton::StickUp,    -now.left.y, now.left.x);
    lean(PadButton::StickDown,   now.left.y, now.left.x);
    lean(PadButton::StickLeft,  -now.left.x, now.left.y);
    lean(PadButton::StickRight,  now.left.x, now.left.y);
    return m_last = now;
}

#ifdef __linux__

Gamepad::~Gamepad() { close(); }

void Gamepad::close()
{
    if (m_device >= 0) ::close(m_device);
    m_device = -1;
    m_axes.clear();
    m_held.clear();
}

bool Gamepad::find()
{
    constexpr int SEARCHES = 60; // Frames from one to the next
    if (m_untilSearch-- > 0) return false;
    m_untilSearch = SEARCHES;

    for (int i = 0; i < 8; ++i)
        if (open("/dev/input/js" + std::to_string(i))) return true;
    return false;
}

bool Gamepad::open(const std::string& path)
{
    m_device = ::open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_device < 0) return false;

    __u8  axes[ABS_CNT]{}, count = 0;
    __u16 buttons[KEY_MAX - BTN_MISC + 1]{};
    m_axisCodes.fill(-1);
    if (ioctl(m_device, JSIOCGAXES, &count) >= 0 && ioctl(m_device, JSIOCGAXMAP, axes) >= 0)
        std::copy_n(axes, std::min<std::size_t>(count, m_axisCodes.size()), m_axisCodes.begin());

    count = 0;
    if (ioctl(m_device, JSIOCGBUTTONS, &count) >= 0 && ioctl(m_device, JSIOCGBTNMAP, buttons) >= 0
        && std::find(buttons, buttons + count, BTN_SOUTH) != buttons + count)
    {
        std::copy_n(buttons, count, m_buttonCodes.begin());
        return true;
    }
    close(); // A joystick of another kind
    return false;
}

bool Gamepad::readRaw(Raw& raw)
{
    if (m_device < 0 && !find()) return false;

    // It starts by telling where everything is, and then what changes
    js_event event;
    ssize_t  size;
    while ((size = ::read(m_device, &event, sizeof event)) == sizeof event)
    {
        const int kind = event.type & ~JS_EVENT_INIT;
        if (kind == JS_EVENT_AXIS && event.number < m_axisCodes.size()) m_axes[m_axisCodes[event.number]] = event.value / 32767.0f;
        if (kind == JS_EVENT_BUTTON) m_held[m_buttonCodes[event.number]] = event.value != 0;
    }
    if (size >= 0 || errno != EAGAIN)
    {
        close(); // Switched off
        return false;
    }

    // By Bluetooth the triggers are pedals. By cable they take the place of the right stick
    const bool hasPedals = std::find(m_axisCodes.begin(), m_axisCodes.end(), ABS_GAS) != m_axisCodes.end();
    const auto trigger   = [&](int code) { return m_axes.contains(code) ? 0.5f + 0.5f * m_axes[code] : 0.0f; };
    raw.left  = { m_axes[ABS_X], m_axes[ABS_Y] };
    raw.right = hasPedals ? sf::Vector2f(m_axes[ABS_Z], m_axes[ABS_RZ]) : sf::Vector2f(m_axes[ABS_RX], m_axes[ABS_RY]);
    raw.cross = { m_axes[ABS_HAT0X], m_axes[ABS_HAT0Y] };
    raw.brake = trigger(hasPedals ? ABS_BRAKE : ABS_Z);
    raw.gas   = trigger(hasPedals ? ABS_GAS : ABS_RZ);
    raw.buttons = { m_held[BTN_A], m_held[BTN_B], m_held[BTN_X], m_held[BTN_Y], m_held[BTN_SELECT], m_held[BTN_START], m_held[BTN_TL], m_held[BTN_TR] };
    raw.leftClick  = m_held[BTN_THUMBL];
    raw.rightClick = m_held[BTN_THUMBR];
    return true;
}

#else

// readRaw() is in GamepadMac.mm

Gamepad::~Gamepad() = default;

bool Gamepad::readSfml(Raw& raw)
{
    // The numbers are those of an Xbox controller connected by Bluetooth. SFML does not give its triggers
    using sf::Joystick::Axis;
    unsigned int id = 0;
    while (id < sf::Joystick::Count && !sf::Joystick::isConnected(id)) ++id;
    if (id == sf::Joystick::Count) return false;

    const auto axis = [&](Axis which) { return sf::Joystick::getAxisPosition(id, which) / 100.0f; };
    const auto held = [&](unsigned int button) { return sf::Joystick::isButtonPressed(id, button); };
    raw.left  = { axis(Axis::X), axis(Axis::Y) };
    raw.right = { axis(Axis::Z), axis(Axis::R) };
    raw.cross = { axis(Axis::PovX), -axis(Axis::PovY) };
    raw.buttons = { held(0), held(1), held(3), held(4), held(10), held(11), held(6), held(7) };
    raw.leftClick  = held(13);
    raw.rightClick = held(14);
    return true;
}

#endif
