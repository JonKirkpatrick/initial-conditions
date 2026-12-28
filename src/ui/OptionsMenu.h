/**
 * @file OptionsMenu.h
 * @brief The options, over the main menu or over a paused game. For the mouse, the keyboard and the controller.
 */

#pragma once

#include "core/Bindings.h"

#include <SFML/Graphics.hpp>

#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

class Renderer2D;

/**
 * @brief Tabs with rows of things to change. The first tab is about the controls.
 *
 * To add a tab, name it in TABS and list its rows in rebuild().
 */
class OptionsMenu
{
public:
    explicit OptionsMenu(Bindings& bindings);

    bool isOpen() const { return m_isOpen; }
    void open();
    void close();

    /// @name What the player does. Only while it is open
    /// @{
    void press(const Input& input, sf::Vector2f mouse = {});
    void release(const Input& input);
    void point(sf::Vector2f mouse); ///< The mouse has moved.
    /// @}

    /** @brief Goes on moving while a key is held down. */
    void update(float dt);

    void draw(Renderer2D& renderer, sf::Vector2u size);

private:
    enum class Step { None, Up, Down, Left, Right, Pick, Clear, Back, NextTab, PreviousTab };

    /// One line. Without anything to change it is a heading.
    struct Row
    {
        std::string                  label;
        std::string                  help;
        std::string_view             action{};  ///< Of a control.
        float*                       amount = nullptr;
        bool*                        toggle = nullptr;
        std::function<void()>        pick{};    ///< Of a button.

        bool isHeading() const { return action.empty() && amount == nullptr && toggle == nullptr && !pick; }
    };

    static Step stepOf(const Input& input);
    void rebuild();
    void take(Step step);
    void move(int way);
    void change(int way);               ///< Left or right.
    void pick();
    void capture(const Input& input);
    void showTab(int tab);
    bool isFixed(const Row& row, Bindings::Device column) const;
    bool pointAt(sf::Vector2f mouse);   ///< Whether something is there.
    sf::FloatRect rowRect(std::size_t row) const;
    sf::FloatRect cellRect(std::size_t row, int column) const;
    sf::FloatRect tabRect(int tab) const;

    Bindings&         m_bindings;
    std::vector<Row>  m_rows;
    int               m_tab      = 0;
    std::size_t       m_row      = 0;
    Bindings::Device  m_column   = Bindings::Device::Desk;
    bool              m_isOpen   = false;
    bool              m_captures = false;        ///< Waits for a key or a button.
    std::optional<Input> m_wanted;               ///< Taken by another action: the player decides.
    std::string       m_notice;                  ///< Said instead of the help, until the next step.
    Input             m_held;                    ///< Repeats.
    float             m_untilRepeat = 0.0f;      ///< Seconds.
    float             m_scale       = 1.0f;      ///< Pixels for each unit of a screen 1080 high.
    sf::Vector2f      m_origin;                  ///< Top left of the panel, in pixels.
};
