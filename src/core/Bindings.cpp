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

/// Counts up whenever buttons of the game as it comes change, so that older files can follow.
constexpr int LAYOUT = 2;

/// What the first layout had elsewhere.
struct Moved { std::string_view action; Input pad; };
const std::array MOVED_SINCE_1{
    Moved{ InputAction::Interact, PadButton::X }, Moved{ InputAction::SwitchView, PadButton::Y },
    Moved{ InputAction::ToggleMap, PadButton::LeftClick }, Moved{ InputAction::Options, PadButton::View }
};

bool counts(Bindings::Where where, Bindings::Place place)
{
    return where == Bindings::Where::Everywhere || (where == Bindings::Where::Foot) == (place == Bindings::Place::Foot);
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
        { InputAction::Sprint,          "Run",                  "Also swims faster. On the controller, the throttle of vehicles as well.", Key::LShift, PadButton::RightTrigger },
        { InputAction::KeepRunning,     "Keep running",         "Runs until you stand still, or press it again.", {}, PadButton::LeftClick, {}, Where::Foot },
        { InputAction::Special,         "Special move",         "Hold it. What it does depends on who you are. RB does it too, unless it has something else to do.", sf::Mouse::Button::Left, PadButton::X, {}, Where::Foot },
        { InputAction::Brake,           "Brake",                "Brakes a vehicle and then reverses. In the biplane, less throttle.", {}, PadButton::LeftTrigger, {}, Where::Vehicle },
        { InputAction::Crouch,          "Crouch or dive",       "In the water it goes down, also in the watercraft. Jump comes up.", Key::C, PadButton::B },
        { InputAction::Interact,        "Use",                  "Opens gates, and gets in and out of vehicles.", Key::E, PadButton::Y },
        { InputAction::Strafe,          "Hold to turn",         "In first person, left and right turn for as long as this is held.", Key::LControl, {} },
        { InputAction::RudderLeft,      "Rudder left",          "In the biplane. Elsewhere LB brakes, unless it has something else to do.", {}, PadButton::LB, {}, Where::Vehicle },
        { InputAction::RudderRight,     "Rudder right",         "In the biplane. Elsewhere RB is the right trigger, unless it has something else to do.", {}, PadButton::RB, {}, Where::Vehicle },
        { InputAction::LookBehind,      "Look behind",          "In the biplane, for as long as it is held.", {}, PadButton::RightClick, {}, Where::Vehicle },
        { InputAction::Recentre,        "Camera behind you",    "Brings it back behind the character.", sf::Mouse::Button::Middle, PadButton::RightClick, {}, Where::Foot },
        { InputAction::Focus,           "Look closer",          "Brings the camera closer for as long as it is held.", sf::Mouse::Button::Right, PadButton::LeftTrigger, {}, Where::Foot },
        { InputAction::NextCharacter,   "Next character",       "Plays on as another one.", Key::Tab, PadButton::LB, {}, Where::Foot },
        { InputAction::SwitchView,      "Switch view",          "In a vehicle, the cockpit or from behind. The key also goes to first person on foot, and back.", Key::V, PadButton::X, {}, Where::Vehicle },
        { InputAction::CameraCloser,    "Camera closer",        "The mouse wheel does this too.", {}, PadButton::PadUp },
        { InputAction::CameraFurther,   "Camera further away",  "The mouse wheel does this too.", {}, PadButton::PadDown },
        { InputAction::ToggleHeadlight, "Headlamp",             "On, automatic or off.", Key::H, PadButton::PadRight },
        { InputAction::ToggleMap,       "Map",                  "Makes the map large, and small again.", Key::M, PadButton::View },
        { InputAction::ToggleCursor,    "Free the mouse",       "Shows the mouse pointer, and hides it again.", Key::F, {} },
        { InputAction::TakePhoto,       "Take a photo",         "Saves the screen to the folder photos, with where you are and where you look.", {}, PadButton::PadLeft },
        { InputAction::Options,         "Pause and options",    "Opens this menu while playing. On the controller, Menu goes to the main menu, which has it too.", Key::P, {} },
    };
}

Bindings::Control* Bindings::find(std::string_view action)
{
    const auto it = std::find_if(m_controls.begin(), m_controls.end(), [&](const Control& control) { return control.action == action; });
    return it == m_controls.end() ? nullptr : &*it;
}

bool Bindings::clash(const Control& a, const Control& b, Input Control::* slot)
{
    if (&a == &b || a.*slot != b.*slot || std::holds_alternative<std::monostate>(a.*slot)) return false;
    return slot == &Control::desk || a.where == b.where || a.where == Where::Everywhere || b.where == Where::Everywhere;
}

std::string_view Bindings::actionOf(const Input& input, Place place) const
{
    if (std::holds_alternative<std::monostate>(input)) return {};
    for (const Control& control : m_controls)
        if (control.desk == input || (control.pad == input && counts(control.where, place))) return control.action;
    if (place == Place::Foot && input == Input(PadButton::RB)) return InputAction::Special;
    return {};
}

std::string_view Bindings::takenBy(std::string_view action, const Input& input) const
{
    const Control* control = const_cast<Bindings*>(this)->find(action);
    if (control == nullptr || std::holds_alternative<std::monostate>(input)) return {};
    Input Control::* const slot = std::holds_alternative<PadButton>(input) ? &Control::pad : &Control::desk;
    Control wanted = *control;
    wanted.*slot   = input;
    for (const Control& other : m_controls)
        if (other.action != action && clash(wanted, other, slot)) return other.action;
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

    const Input before = control->*slot;
    control->*slot = input;
    std::vector<Control*> losers;
    for (Control& other : m_controls)
        if (clash(*control, other, slot)) losers.push_back(&other);
    for (Control* loser : losers)
    {
        loser->*slot = before;
        if (std::any_of(m_controls.begin(), m_controls.end(), [&](const Control& other) { return clash(*loser, other, slot); })) loser->*slot = {};
    }
}

std::string_view Bindings::reservedFor(const Input& input)
{
    if (input == Input(sf::Keyboard::Scancode::Escape) || input == Input(PadButton::Menu)) return "going to the main menu";
    if (input == Input(sf::Keyboard::Scancode::F12)) return "the debug overlay";
    if (const auto* button = std::get_if<PadButton>(&input); button != nullptr && *button >= PadButton::StickUp) return "moving";
    return {};
}

float Bindings::pulled(std::string_view action, const PadState& pad, Place place) const
{
    const auto* button = std::get_if<PadButton>(&inputOf(action, Device::Pad));
    if (button == nullptr) return 0.0f;

    const auto trigger = [&](float way, PadButton above)
    {
        const std::string_view other = actionOf(above, place);
        const bool isFree = other.empty() || (place == Place::Vehicle && (other == InputAction::RudderLeft || other == InputAction::RudderRight));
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
        const bool isOld = saved.value("layout", 1) < LAYOUT;
        std::vector<std::string_view> chosen; // By the player, or saved like that for them
        for (Control& control : loaded.m_controls)
        {
            const auto entry = saved.at("controls").find(std::string(control.action));
            if (entry == saved.at("controls").end()) continue; // Newer than the file
            control.desk = fromJson(entry->at("desk"), Device::Desk);
            if (!control.fixedPad.empty()) continue;
            const Input pad = fromJson(entry->at("pad"), Device::Pad);
            if (isOld && std::any_of(MOVED_SINCE_1.begin(), MOVED_SINCE_1.end(), [&](const Moved& moved) { return moved.action == control.action && moved.pad == pad; })) continue; // It moves along
            control.pad = pad;
            chosen.push_back(control.action);
        }
        // What is newer than the file must not take a key from what the player chose
        const auto isNew = [&](const Control& control, Input Control::* slot)
        {
            return slot == &Control::desk ? !known.contains(std::string(control.action)) : std::find(chosen.begin(), chosen.end(), control.action) == chosen.end();
        };
        for (Control& control : loaded.m_controls)
            for (Input Control::* slot : { &Control::desk, &Control::pad })
                if (isNew(control, slot) && std::any_of(loaded.m_controls.begin(), loaded.m_controls.end(), [&](const Control& other) { return !isNew(other, slot) && clash(control, other, slot); }))
                    control.*slot = {};
        for (Control& control : loaded.m_controls)
            for (Input Control::* slot : { &Control::desk, &Control::pad })
                if (!reservedFor(control.*slot).empty() || std::any_of(loaded.m_controls.data(), &control, [&](const Control& earlier) { return clash(control, earlier, slot); }))
                    control.*slot = {}; // The first one that has it keeps it

        const nlohmann::json& feels = saved.at("feel");
        const auto speed = [&](const char* name) { return std::clamp(feels.value(name, 1.0f), SLOWEST, FASTEST); };
        loaded.feel = { .mouse = speed("mouse"), .stick = speed("stick"), .flipsLook = feels.value("flipsLook", false), .flipsFlying = feels.value("flipsFlying", false),
                        .pullsUp = feels.value("pullsUp", true), .orbits = feels.value("orbits", true), .leftTurns = feels.value("leftTurns", true) };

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
    saved["layout"] = LAYOUT;
    for (const Control& control : m_controls)
        saved["controls"][std::string(control.action)] = { { "desk", toJson(control.desk) }, { "pad", toJson(control.pad) } };
    saved["feel"] = { { "mouse", feel.mouse }, { "stick", feel.stick }, { "flipsLook", feel.flipsLook }, { "flipsFlying", feel.flipsFlying }, { "orbits", feel.orbits }, { "leftTurns", feel.leftTurns }, { "pullsUp", feel.pullsUp } };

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
