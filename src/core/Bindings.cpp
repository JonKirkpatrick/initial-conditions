#include "core/Bindings.h"
#include "core/InputBindings.h"

#include <SFML/System/String.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace {

constexpr std::array<std::string_view, static_cast<std::size_t>(PadButton::Count)> PAD_NAMES{
    "A", "B", "X", "Y", "View", "Menu", "LB", "RB", "LT", "RT", "Left stick click", "Right stick click",
    "D-pad up", "D-pad down", "D-pad left", "D-pad right", "Stick up", "Stick down", "Stick left", "Stick right"
};
constexpr std::array<std::string_view, sf::Mouse::ButtonCount> MOUSE_NAMES{
    "Left mouse", "Right mouse", "Middle mouse", "Mouse back", "Mouse forward"
};

nlohmann::json toJson(const Input& input)
{
    if (const auto* key = std::get_if<sf::Keyboard::Scancode>(&input)) return { { "key", static_cast<int>(*key) }, { "name", nameOf(input) } };
    if (const auto* button = std::get_if<sf::Mouse::Button>(&input))   return { { "mouse", static_cast<int>(*button) }, { "name", nameOf(input) } };
    if (std::holds_alternative<PadButton>(input))                      return { { "pad", nameOf(input) } };
    return nullptr;
}

/// Throws if it is nothing that this device has.
Input fromJson(const nlohmann::json& json, Bindings::Device device)
{
    if (json.is_null()) return {};
    if (device == Bindings::Device::Pad)
    {
        const auto it = std::find(PAD_NAMES.begin(), PAD_NAMES.end(), json.at("pad").get<std::string>());
        if (it == PAD_NAMES.end()) throw std::runtime_error("no such button");
        return static_cast<PadButton>(it - PAD_NAMES.begin());
    }
    const bool isKey  = json.contains("key");
    const int  number = json.at(isKey ? "key" : "mouse").get<int>();
    if (number < 0 || number >= static_cast<int>(isKey ? sf::Keyboard::ScancodeCount : sf::Mouse::ButtonCount)) throw std::runtime_error("no such key");
    return isKey ? Input(static_cast<sf::Keyboard::Scancode>(number)) : Input(static_cast<sf::Mouse::Button>(number));
}

} // namespace

std::string nameOf(const Input& input)
{
    if (const auto* key = std::get_if<sf::Keyboard::Scancode>(&input))
    {
        std::string name = sf::Keyboard::getDescription(*key).toAnsiString();
        if (name.size() == 1 && name[0] >= 'a' && name[0] <= 'z') name[0] += 'A' - 'a'; // As on the key itself
        return name;
    }
    if (const auto* button = std::get_if<sf::Mouse::Button>(&input))   return std::string(MOUSE_NAMES[static_cast<std::size_t>(*button)]);
    if (const auto* button = std::get_if<PadButton>(&input))           return std::string(PAD_NAMES[static_cast<std::size_t>(*button)]);
    return "-";
}

void Bindings::reset()
{
    using Key = sf::Keyboard::Scancode;
    feel = {};
    m_controls = {
        { InputAction::MoveForward,     "Forward",              "Throttle in the buggy, the watercraft and the biplane.", Key::W, {}, "Left stick" },
        { InputAction::MoveBackward,    "Back",                 "In vehicles, brake and then reverse. In the biplane, less throttle.", Key::S, {}, "Left stick" },
        { InputAction::MoveLeft,        "Left",                 "In vehicles it steers, and rolls the biplane. There it is always the left stick.", Key::A, {}, "Left stick" },
        { InputAction::MoveRight,       "Right",                "In vehicles it steers, and rolls the biplane. There it is always the left stick.", Key::D, {}, "Left stick" },
        { InputAction::Jump,            "Jump",                 "Also the handbrake of the buggy, and the leap of the watercraft.", Key::Space, PadButton::A },
        { InputAction::Sprint,          "Roll or run",          "On the controller, also the throttle of vehicles.", Key::LShift, PadButton::RightTrigger },
        { InputAction::Brake,           "Brake",                "Brakes a vehicle and then reverses. In the biplane, less throttle.", {}, PadButton::LeftTrigger },
        { InputAction::Crouch,          "Crouch or dive",       "On foot, while swimming, and in the watercraft.", Key::C, PadButton::B },
        { InputAction::Interact,        "Use",                  "Opens gates, and gets in and out of vehicles.", Key::E, PadButton::X },
        { InputAction::Strafe,          "Hold to turn",         "On foot, left and right turn for as long as this is held.", Key::LControl, {} },
        { InputAction::RudderLeft,      "Rudder left",          "In the biplane. Elsewhere LB brakes, unless it has something else to do.", {}, PadButton::LB },
        { InputAction::RudderRight,     "Rudder right",         "In the biplane. Elsewhere RB is the right trigger, unless it has something else to do.", {}, PadButton::RB },
        { InputAction::LookBehind,      "Look behind",          "In the biplane, for as long as it is held.", {}, PadButton::RightClick },
        { InputAction::SwitchView,      "Switch view",          "Character or on foot. In a vehicle, the cockpit or from behind.", Key::V, PadButton::Y },
        { InputAction::CameraCloser,    "Camera closer",        "The mouse wheel does this too.", {}, PadButton::PadUp },
        { InputAction::CameraFurther,   "Camera further away",  "The mouse wheel does this too.", {}, PadButton::PadDown },
        { InputAction::ToggleHeadlight, "Headlamp",             "On, automatic or off.", Key::H, PadButton::PadRight },
        { InputAction::ToggleMap,       "Map",                  "Makes the map large, and small again.", Key::M, PadButton::LeftClick },
        { InputAction::ToggleCursor,    "Free the mouse",       "Shows the mouse pointer, and hides it again.", Key::F, {} },
        { InputAction::TakePhoto,       "Take a photo",         "Saves the screen to the folder photos, with where you are and where you look.", {}, PadButton::PadLeft },
        { InputAction::Options,         "Pause and options",    "Opens this menu while playing.", Key::P, PadButton::View },
    };
}

Bindings::Control* Bindings::find(std::string_view action)
{
    const auto it = std::find_if(m_controls.begin(), m_controls.end(), [&](const Control& control) { return control.action == action; });
    return it == m_controls.end() ? nullptr : &*it;
}

std::string_view Bindings::actionOf(const Input& input) const
{
    if (std::holds_alternative<std::monostate>(input)) return {};
    for (const Control& control : m_controls)
        if (control.desk == input || control.pad == input) return control.action;
    return {};
}

const Input& Bindings::inputOf(std::string_view action, Device device) const
{
    static const Input NONE;
    const Control* control = const_cast<Bindings*>(this)->find(action);
    return control == nullptr ? NONE : device == Device::Desk ? control->desk : control->pad;
}

void Bindings::bind(std::string_view action, Device device, const Input& input)
{
    Input Control::* const slot = device == Device::Desk ? &Control::desk : &Control::pad;
    const bool fits = std::holds_alternative<std::monostate>(input) || std::holds_alternative<PadButton>(input) == (device == Device::Pad);
    Control* control = find(action);
    if (control == nullptr || !fits || !reservedFor(input).empty() || (device == Device::Pad && !control->fixedPad.empty())) return;

    const std::string_view other = actionOf(input);
    const Input before = control->*slot;
    if (!other.empty()) find(other)->*slot = before;
    find(action)->*slot = input;
}

std::string_view Bindings::reservedFor(const Input& input)
{
    if (input == Input(sf::Keyboard::Scancode::Escape) || input == Input(PadButton::Menu)) return "going to the main menu";
    if (input == Input(sf::Keyboard::Scancode::F12)) return "the debug overlay";
    if (const auto* button = std::get_if<PadButton>(&input); button != nullptr && *button >= PadButton::StickUp) return "moving";
    return {};
}

float Bindings::pulled(std::string_view action, const PadState& pad, bool flies) const
{
    const auto* button = std::get_if<PadButton>(&inputOf(action, Device::Pad));
    if (button == nullptr) return 0.0f;

    const auto trigger = [&](float way, PadButton above)
    {
        const std::string_view other = actionOf(above);
        const bool isFree = other.empty() || (!flies && (other == InputAction::RudderLeft || other == InputAction::RudderRight));
        return pad.holds(above) && isFree ? 1.0f : way;
    };
    if (*button == PadButton::LeftTrigger)  return trigger(pad.brake, PadButton::LB);
    if (*button == PadButton::RightTrigger) return trigger(pad.gas, PadButton::RB);
    return pad.holds(*button) ? 1.0f : 0.0f;
}

void Bindings::load(const std::string& path)
{
    m_path = path;
    std::ifstream file(path);
    if (!file) return;
    try
    {
        const nlohmann::json saved = nlohmann::json::parse(file);
        Bindings loaded;

        // All at once, because one after the other they would swap with each other
        const nlohmann::json& known = saved.at("controls");
        for (Control& control : loaded.m_controls)
        {
            const auto entry = saved.at("controls").find(std::string(control.action));
            if (entry == saved.at("controls").end()) continue; // Newer than the file
            control.desk = fromJson(entry->at("desk"), Device::Desk);
            if (control.fixedPad.empty()) control.pad = fromJson(entry->at("pad"), Device::Pad);
        }
        // What is newer than the file must not take a key from what the player chose
        const auto isNew = [&](const Control& control) { return !known.contains(std::string(control.action)); };
        for (Control& control : loaded.m_controls)
            for (Input Control::* slot : { &Control::desk, &Control::pad })
                if (isNew(control) && std::any_of(loaded.m_controls.begin(), loaded.m_controls.end(), [&](const Control& other) { return !isNew(other) && other.*slot == control.*slot; }))
                    control.*slot = {};
        for (Control& control : loaded.m_controls)
            for (Input Control::* slot : { &Control::desk, &Control::pad })
                if (!reservedFor(control.*slot).empty() || (!std::holds_alternative<std::monostate>(control.*slot) && loaded.actionOf(control.*slot) != control.action))
                    control.*slot = {}; // The first one that has it keeps it

        const nlohmann::json& feels = saved.at("feel");
        const auto speed = [&](const char* name) { return std::clamp(feels.value(name, 1.0f), SLOWEST, FASTEST); };
        loaded.feel = { .mouse = speed("mouse"), .stick = speed("stick"), .flipsLook = feels.value("flipsLook", false), .flipsFlying = feels.value("flipsFlying", false),
                        .pullsUp = feels.value("pullsUp", true), .leftTurns = feels.value("leftTurns", true) };

        m_controls = loaded.m_controls;
        feel       = loaded.feel;
    }
    catch (const std::exception& error)
    {
        std::cerr << "Cannot read " << path << ", so the controls stay as they are: " << error.what() << std::endl;
    }
}

void Bindings::save() const
{
    if (m_path.empty()) return;
    nlohmann::json saved;
    for (const Control& control : m_controls)
        saved["controls"][std::string(control.action)] = { { "desk", toJson(control.desk) }, { "pad", toJson(control.pad) } };
    saved["feel"] = { { "mouse", feel.mouse }, { "stick", feel.stick }, { "flipsLook", feel.flipsLook }, { "flipsFlying", feel.flipsFlying }, { "leftTurns", feel.leftTurns }, { "pullsUp", feel.pullsUp } };

    // Never half a file, whatever happens meanwhile
    const std::string fresh = m_path + ".new";
    {
        std::ofstream file(fresh);
        file << saved.dump(4, ' ', false, nlohmann::json::error_handler_t::replace) << "\n";
        if (!file.flush())
        {
            std::cerr << "Cannot save the controls to " << m_path << std::endl;
            return;
        }
    }
    std::error_code error;
    std::filesystem::rename(fresh, m_path, error);
    if (error) std::cerr << "Cannot save the controls to " << m_path << ": " << error.message() << std::endl;
}
