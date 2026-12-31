/**
 * @file ImGuiLayer.h
 * @brief Connects Dear ImGui to the SFML window and to OpenGL.
 *
 * ImGui's own OpenGL 3 backend does the drawing, so the overlay works in the core-profile
 * contexts that macOS requires. ImGui has no SFML backend, so this class supplies the input.
 */

#pragma once

#include <SFML/Window/Cursor.hpp>
#include <SFML/Window/Event.hpp>
#include <SFML/Window/Window.hpp>
#include <array>
#include <optional>

struct ImFont;

/**
 * @brief Owns the ImGui context, feeds it window events and draws it.
 *
 * Must be created and destroyed while the window's OpenGL context is active. The window keeps
 * using the cursors owned here, so give it another one before destroying this object.
 */
class ImGuiLayer
{
public:

    /** @brief Creates the ImGui context and its OpenGL objects. */
    explicit ImGuiLayer(sf::Window& window);
    ~ImGuiLayer();

    ImGuiLayer(const ImGuiLayer&) = delete;
    ImGuiLayer& operator=(const ImGuiLayer&) = delete;

    /** @brief Passes a mouse, keyboard or focus event to ImGui. */
    void processEvent(const sf::Event& event);

    /**
     * @brief Starts a frame. ImGui widgets can be created from here until `render()`.
     * @param dt Time since the previous frame.
     * @param mouseCaptured `true` while the mouse steers the camera. The overlay then ignores it.
     */
    void beginFrame(sf::Time dt, bool mouseCaptured);

    /** @brief Ends the frame and draws it over the window. */
    void render();

    /** @brief Whether the mouse is over the overlay, so the game should ignore it. */
    bool wantsMouse() const;

    /** @brief A font for the player, in the size that suits the window. The overlay has a smaller one. */
    ImFont* readingFont() const { return m_readingFont; }

private:

    /** @brief Shows the cursor shape ImGui asked for, such as resize arrows. */
    void updateCursor();

    static constexpr std::size_t kCursorCount = 8;

    sf::Window& m_window;                                         ///< Window that supplies input and size.
    std::array<std::optional<sf::Cursor>, kCursorCount> m_cursors; ///< Indexed by `ImGuiMouseCursor`. Empty if the system lacks the shape.
    ImFont* m_readingFont = nullptr;
    int m_currentCursor = 0;                                      ///< `ImGuiMouseCursor` last given to the window.
};
