/**
 * @file Bindings.h
 * @brief What every key and button does while playing, and how quickly the view turns. The player can change it.
 */

#pragma once

#include "core/Gamepad.h"

#include <SFML/Window/Keyboard.hpp>
#include <SFML/Window/Mouse.hpp>

#include <string>
#include <string_view>
#include <variant>
#include <vector>

/** @brief One key, mouse button or button of the controller. Empty is nothing at all. */
using Input = std::variant<std::monostate, sf::Keyboard::Scancode, sf::Mouse::Button, PadButton>;

/** @brief The name to show for an input, such as "Left Shift" or "RB". */
std::string nameOf(const Input& input);

/**
 * @brief The controls of the game itself. Menus have fixed ones, so that nobody can lock themselves out.
 */
class Bindings
{
public:
    /// Which of the two inputs of an action.
    enum class Device { Desk, Pad };

    /// Where the player is. A button of the controller may do one thing on foot and another in a vehicle.
    enum class Place { Foot, Vehicle, Aeroplane };

    /// Where a button of the controller counts.
    enum class Where { Everywhere, Foot, Vehicle };

    /// One thing the player can do.
    struct Control
    {
        std::string_view action;      ///< One of InputAction.
        std::string_view label;
        std::string_view help;        ///< What it does where.
        Input            desk;        ///< Key or mouse button.
        Input            pad;
        std::string_view fixedPad{};  ///< Said instead of a button, if a stick always does this.
        Where            where = Where::Everywhere; ///< For the button. A key does the same everywhere.
    };

    /// How the view answers.
    struct Feel
    {
        float mouse = 1.0f;        ///< Times the usual speed.
        float stick = 1.0f;        ///< Likewise.
        bool  flipsLook  = false;  ///< Up and down the other way round.
        bool  flipsFlying = false; ///< The same for flying with the mouse.
        bool  pullsUp     = true;  ///< Pulling the stick of the controller back makes the biplane climb.
        bool  orbits      = true;  ///< Without a vehicle the player turns the camera, and the character goes where they push. Otherwise they turn the character.
        bool  leftTurns   = true;  ///< If it does not orbit: without a vehicle the left stick turns and the right one steps aside, instead of the other way round.
    };
    static constexpr float SLOWEST = 0.2f, FASTEST = 3.0f;

    Bindings() { reset(); }

    /** @brief Back to how the game came. */
    void reset();

    /** @brief Takes over what was saved, as far as it makes sense. Without a file nothing changes. */
    void load(const std::string& path);

    /** @brief Saves to where it was loaded from. */
    void save() const;

    const std::vector<Control>& controls() const { return m_controls; }

    /** @brief The action of an input, or an empty string. RB does the special move on foot as well, unless it has something else to do there. */
    std::string_view actionOf(const Input& input, Place place = Place::Foot) const;

    /** @brief The action that would lose this input if another one got it, or an empty string. */
    std::string_view takenBy(std::string_view action, const Input& input) const;

    /** @brief The input of an action. */
    const Input& inputOf(std::string_view action, Device device) const;

    /** @brief Gives an action another input. Whatever had that input gets the old one instead, or none if that is in use where it counts. */
    void bind(std::string_view action, Device device, const Input& input);

    /** @brief Leaves an action without an input. */
    void clear(std::string_view action, Device device) { bind(action, device, {}); }

    /** @brief Whether an input always does the same, and why. Empty if the player may use it. */
    static std::string_view reservedFor(const Input& input);

    /** @brief How far an action's button or trigger is pulled, from 0 to 1. The buttons above the triggers stand in for them while they do nothing else.
     * @param place Where the player is. Only the biplane has a rudder. */
    float pulled(std::string_view action, const PadState& pad, Place place = Place::Vehicle) const;

    Feel feel;

private:
    Control* find(std::string_view action);
    static bool clash(const Control& a, const Control& b, Input Control::* slot); ///< Whether they need the same input at the same time.

    std::vector<Control> m_controls;
    std::string          m_path; ///< Empty until something was loaded: then nothing is saved.
};
