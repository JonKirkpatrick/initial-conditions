#pragma once

#include "scenes/Scene.h"
#include "core/Assets.h"
#include "core/Bindings.h"
#include "core/Gamepad.h"
#include "core/InputBindings.h"
#include "ui/ImGuiLayer.h"
#include "ui/OptionsMenu.h"
#include "ui/Renderer2D.h"
           
#include <chrono>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>

/**
 * @brief Map alias connecting unique string identifiers to shared Scene instances.
 */
using SceneMap = std::map<std::string, std::shared_ptr<Scene>>;

/**
 * @brief Core engine class managing the main loop, window rendering, input dispatch, and scene switching.
 * 
 * The GameEngine serves as the central orchestrator for the application. It owns the main 
 * `sf::RenderWindow`, drives the primary frame loop, routes keyboard and mouse events 
 * to semantic Action bindings, and manages active and historical game scenes.
 */
class GameEngine
{

protected:
    /// Cursor the window falls back to at shutdown. Declared before the window so it outlives it.
    std::optional<sf::Cursor> m_defaultCursor = sf::Cursor::createFromSystem(sf::Cursor::Type::Arrow);
    sf::RenderWindow        m_window;           ///< The main SFML rendering window.
    std::unique_ptr<Renderer2D> m_renderer2D;   ///< Shader-based renderer for menus and the HUD.
    std::unique_ptr<ImGuiLayer> m_imgui;        ///< Debug overlay.
    std::string             m_currentScene;     ///< Key identifier for the currently active scene.
    std::string             m_previousScene = "MENU"; ///< Key identifier for the immediately preceding scene.
    std::string             m_oneBeforeThat;    ///< Key identifier for the scene two transitions prior.
    SceneMap                m_sceneMap;         ///< Registry storing all loaded scene instances by name.
    Bindings                m_bindings;         ///< What keys and buttons do in the game.
    OptionsMenu             m_options{ m_bindings }; ///< Over the current scene, which waits meanwhile.
    bool                    m_isPaused = false; ///< The current scene waits for the options to close.
    bool                    m_wasCaptured = false; ///< Whether the mouse was captured before that.
    Gamepad                 m_gamepad;          ///< Finds and reads the controller.
    PadState                m_pad;              ///< What the controller did in the last frame.
    /// Where the state of the controller comes from. It only plays while the window is in front.
    std::function<PadState()> m_readPad = [this] { const PadState now = m_gamepad.read(); return m_window.hasFocus() ? now : PadState{}; };
    size_t                  m_simulationSpeed = 1; ///< Multiplier tick count for simulation updates per frame.
    bool                    m_running = true;   ///< Flag controlling the lifetime of the main loop.
    sf::Clock               m_deltaClock;       ///< Clock measuring frame delta time.
    std::chrono::steady_clock::duration   m_framePeriod{}; ///< Shortest time from frame to frame, or 0 for no limit.
    std::chrono::steady_clock::time_point m_nextFrame;     ///< When the next frame may start.
    sf::Clock               m_elapsedTime;      ///< Total runtime clock since initialization.
    size_t                  m_totalKeyPresses = 0; ///< Lifetime counter of physical key presses.
    sf::Keyboard::Scancode  m_lastKeyPressed = sf::Keyboard::Scancode::Unknown; ///< Most recently pressed key scancode.
           
    /**
     * @brief Initializes engine subsystems and loads configuration options from disk.
     * @param path File path to the engine configuration file.
     */
    void init(const std::string & path);

    /**
     * @brief Hands what the controller does to the current scene, or to the options.
     */
    void sPadInput();

    /**
     * @brief A key or a button goes down or up, for the options or for the current scene.
     */
    void handle(const Input& input, bool isDown, sf::Vector2i mouse = {});

    /** @brief Lets the scene go on once the options have closed. */
    void resumeScene();

    /**
     * @brief Per-frame system update step driving input processing, logic updates, and rendering.
     */
    void update();

    /** @brief Waits as long as the frame limit asks, if there is one. */
    void waitForNextFrame();

    /**
     * @brief Polls window events, processes input, and routes actions to the current scene.
     */
    void sUserInput();

    /**
     * @brief Retrieves a pointer to the currently active Scene.
     * @return Shared pointer to active `Scene`, or `nullptr` if no active scene exists.
     */
    std::shared_ptr<Scene> currentScene();

public:
    /**
     * @brief Constructs the GameEngine and initializes subsystems using the specified config file.
     * @param path File path to initialization asset/config file.
     */
    GameEngine(const std::string & path);

    /** @brief Gives the window back a cursor that outlives the debug overlay. */
    ~GameEngine();

    /// @name Scene Management
    /// @{

    /**
     * @brief Changes the active scene or registers a new scene instance.
     * @param sceneName Identifier name of the scene to switch to.
     * @param scene Shared pointer to the new Scene object.
     * @param endCurrentScene If `true`, informs the active scene to terminate before switching.
     * @param forceNewScene If `true`, replaces any existing scene with the same name in the scene map.
     */
    void changeScene(const std::string & sceneName, std::shared_ptr<Scene> scene, bool endCurrentScene = false, bool forceNewScene = false);

    /** @brief A scene that is open or waits in the background, or nothing. */
    std::shared_ptr<Scene> scene(const std::string& sceneName) const;

    /** @brief Gives up a scene that waits in the background. The one that is open stays. */
    void endScene(const std::string& sceneName);

    /**
     * @brief Gets the name of the previous scene.
     * @return String identifier of the previous scene.
     */
    std::string getPreviousScene() const;

    /**
     * @brief Gets the name of the scene active prior to the previous scene.
     * @return String identifier of the target historical scene.
     */
    std::string getOneBeforeThat() const;

    /// @}

    /// @name Lifecycle & Execution Control
    /// @{

    /**
     * @brief Starts the main game loop. Blocks until the application is closed or quit() is called.
     */
    void run();

    /**
     * @brief Signals the engine to shut down and break out of the main loop.
     */
    void quit();

    /**
     * @brief Checks if the engine loop is currently running.
     * @return `true` if running, `false` if shut down pending.
     */
    bool isRunning();

    /// @}

    /// @name Input Handling & Registration
    /// @{

    /** @brief The controls that the player can change. */
    const Bindings& bindings() const { return m_bindings; }

    /** @brief Pauses the current scene and shows the options over it. */
    void openOptions();

    /**
     * @brief Clears pending input action queues and resets press state accumulators.
     */
    void flushInput();

    /**
     * @brief Retrieves total physical key press count since program start.
     * @return Lifetime key press count.
     */
    size_t getTotalKeyPresses() const;

    /**
     * @brief Gets the scancode of the most recently pressed key.
     * @return `sf::Keyboard::Scancode` of last pressed key.
     */
    sf::Keyboard::Scancode getLastKeyPressed() const;

    /// @}

    /// @name Window & Hardware State Accessors
    /// @{

    /**
     * @brief Accesses the main SFML window reference.
     * @return Non-const reference to the main `sf::RenderWindow`.
     */
    sf::RenderWindow & window();

    /**
     * @brief Accesses the shader-based 2D renderer for menus and the HUD.
     */
    Renderer2D& renderer2D() { return *m_renderer2D; }

    /** @brief The font for what the player reads and writes in ImGui, large enough for this screen. */
    ImFont* readingFont() const { return m_imgui->readingFont(); }

    /**
     * @brief Gets the total time elapsed since engine initialization.
     * @return Const reference to internal clock measuring lifetime runtime.
     */
    const sf::Clock& getElapsedClock() const;

    bool m_mouseCaptured = false; ///< Tracks whether the cursor is constrained to the window bounds.

    /**
     * @brief Moves the cursor to the window centre, from which captured movement is measured.
     */
    void recenterMouse();

    /**
     * @brief Enables or disables mouse capture, constraining cursor to window and hiding cursor icon.
     * @param captured `true` to lock and hide cursor, `false` to release and show it.
     */
    void setMouseCaptured(bool captured) {
        if (captured) { recenterMouse(); }
        m_mouseCaptured = captured;
        m_window.setMouseCursorVisible(!captured);
        m_window.setMouseCursorGrabbed(captured);
    }

    /**
     * @brief Checks if the mouse cursor is currently captured/grabbed.
     * @return `true` if mouse is locked to window, `false` otherwise.
     */
    bool isMouseCaptured() const {
        return m_mouseCaptured;
    }

    /// @}
};