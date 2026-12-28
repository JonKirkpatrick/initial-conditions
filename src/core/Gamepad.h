/**
 * @file Gamepad.h
 * @brief Reads a game controller with two sticks, such as the Xbox Wireless Controller.
 */

#pragma once

#include <SFML/System/Vector2.hpp>

#include <array>
#include <bitset>
#include <map>
#include <string>

/** @brief Buttons, named as on an Xbox controller. A stick pushed far to one side counts as one as well. */
enum class PadButton
{
    A, B, X, Y, View, Menu, LB, RB, LeftTrigger, RightTrigger, LeftClick, RightClick,
    PadUp, PadDown, PadLeft, PadRight, StickUp, StickDown, StickLeft, StickRight, Count
};

/** @brief What a controller is doing at one moment. Without a controller everything is let go. */
struct PadState
{
    sf::Vector2f left;          ///< Left stick, to the right and down, no longer than 1. Exactly 0 when let go.
    sf::Vector2f right;         ///< The same for the right stick.
    float        brake = 0.0f;  ///< Left trigger, from 0 to 1. Pulled halfway it counts as a button as well.
    float        gas   = 0.0f;  ///< The same for the right trigger.
    std::bitset<static_cast<std::size_t>(PadButton::Count)> buttons; ///< Held down now.

    bool holds(PadButton button) const { return buttons[static_cast<std::size_t>(button)]; }
    void set(PadButton button, bool isHeld) { buttons[static_cast<std::size_t>(button)] = isHeld; }
};

/**
 * @brief Finds the first controller by itself, whenever it is switched on.
 *
 * Linux and macOS are asked directly, because SFML leaves out the triggers of controllers connected by Bluetooth.
 */
class Gamepad
{
public:
    Gamepad() = default;
    ~Gamepad();
    Gamepad(const Gamepad&) = delete;
    Gamepad& operator=(const Gamepad&) = delete;

    /** @brief What it is doing now. */
    PadState read();

    /** @brief Leaves out the small movements of a stick at rest, and starts from 0 after those. */
    static sf::Vector2f withoutRest(sf::Vector2f stick);

private:
    /// Everything as the controller gives it. Sticks go to the right and down.
    struct Raw
    {
        sf::Vector2f left, right, cross;
        float        brake = 0.0f, gas = 0.0f;
        std::array<bool, 8> buttons{}; ///< In the order of PadButton.
        bool         leftClick = false, rightClick = false;
    };

    PadState m_last;
#ifdef __linux__
    bool find();
    bool open(const std::string& path); ///< Whether there is a controller with sticks.
    void close();

    int                   m_device = -1;     ///< Its file, or -1 without a controller.
    int                   m_untilSearch = 0; ///< Frames until it looks for one again.
    std::array<int, 64>   m_axisCodes{};     ///< What Linux calls each of its axes.
    std::array<int, 1024> m_buttonCodes{};   ///< Likewise.
    std::map<int, float>  m_axes;            ///< By code, from -1 to 1.
    std::map<int, bool>   m_held;            ///< By code.
#else
    bool readSfml(Raw& raw); ///< For controllers that Apple does not know. Without triggers.

    int  m_unknown = 0;      ///< Frames for which only SFML has known of one.
#endif
    bool readRaw(Raw& raw);
};
