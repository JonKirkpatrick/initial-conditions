#include <GL/glew.h>
#include "core/GameEngine.h"
#include "core/Assets.h"
#include "scenes/Scene_Menu.h"
#include "core/InputBindings.h"
#include <algorithm>
#include <iostream>
#include <chrono>
#include <thread>
#include <utility>

#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#endif

GameEngine::GameEngine(const std::string & path)
{
    init(path);
}

GameEngine::~GameEngine()
{
    // The overlay owns the cursor it last gave the window, and is destroyed first. On X11
    // the window sets its last cursor again as it closes, so switch to one that is still valid.
    if (m_defaultCursor)
        m_window.setMouseCursor(*m_defaultCursor);
}

void GameEngine::init(const std::string & path)
{
    sf::ContextSettings settings;
    settings.antiAliasingLevel = 8;
    settings.depthBits = 24;
    settings.stencilBits = 8;
    // The engine's shaders require OpenGL 4.1, the newest version macOS supports.
    settings.majorVersion = 4;
    settings.minorVersion = 1;

    loadDefaultBindings();
    std::cout << "Loading sprite sheets..." << std::endl;
    auto modes = sf::VideoMode::getFullscreenModes();
    if (modes.empty())
    {
        std::cerr << "No video modes available!" << std::endl;
        std::exit(1);
    }
    auto desktop = sf::VideoMode::getDesktopMode();
    std::cout << "desktop: " << desktop.size.x << "x" << desktop.size.y << "\n";

    // macOS only offers OpenGL 4.1 as a core profile. Use the same profile everywhere, so
    // that calls it does not support fail on every platform. SFML's own drawing functions
    // need the older compatibility profile, so draw with Renderer2D instead.
    settings.attributeFlags = sf::ContextSettings::Attribute::Core;

    m_window.create(desktop, "Initial Conditions", sf::Style::None,
                sf::State::Fullscreen, settings);
    m_window.setPosition({0, 0});
    m_window.setVerticalSyncEnabled(true);
#ifdef __APPLE__
    // macOS may ignore vertical sync for OpenGL, so also keep to the refresh rate of the screen
    double refreshRate = 0.0;
    if (CGDisplayModeRef mode = CGDisplayCopyDisplayMode(CGMainDisplayID()))
    {
        refreshRate = CGDisplayModeGetRefreshRate(mode);
        CGDisplayModeRelease(mode);
    }
    if (refreshRate < 1.0) refreshRate = 60.0; // Some built-in screens do not tell
    m_framePeriod = std::chrono::nanoseconds(static_cast<long long>(1e9 / refreshRate));
#endif
    m_window.setKeyRepeatEnabled(false);

    // Give the window manager / compositor a brief window to apply fullscreen
    // geometry and emit any initial Resized event before locking in glViewport.
    using clock = std::chrono::steady_clock;
    const auto deadline = clock::now() + std::chrono::milliseconds(250);

    while (clock::now() < deadline)
    {
        while (auto ev = m_window.pollEvent())
        {
            // Process any events that need handling.
        }

        if (m_window.getSize() == desktop.size)
            break;

        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }

    sf::Vector2u fb = m_window.getSize();

    if (fb != desktop.size)
    {
        std::cerr << "Warning: Fullscreen dimensions differ from desktop mode. "
                << "Expected " << desktop.size.x << "x" << desktop.size.y
                << ", received " << fb.x << "x" << fb.y << '\n';
    }

    glViewport(0, 0, fb.x, fb.y);

    glewExperimental = GL_TRUE;
    GLenum err = glewInit();
    if (err != GLEW_OK) {
        std::cerr << "GLEW init failed: " << glewGetErrorString(err) << std::endl;
    }
    // GLEW may probe unsupported entry points while initializing and leave a
    // benign GL_INVALID_ENUM in the error queue. Clear that probe error before
    // SFML starts checking subsequent OpenGL calls.
    while (glGetError() != GL_NO_ERROR) {}
    std::cout << glGetString(GL_VERSION) << std::endl;

    std::cout << "window: " << m_window.getSize().x << "x" << m_window.getSize().y << "\n";
    GLint vp[4];
    glGetIntegerv(GL_VIEWPORT, vp);
    std::cout << "viewport: " << vp[2] << "x" << vp[3] << "\n";

    // Models add their materials after the fixed ones, whose indices the shaders rely on
    Assets::Instance().loadFromMaterialJSON("materials.json");
    Assets::Instance().loadFromFile(path);
    Assets::Instance().loadFromSpeciesJSON("species.json");
    Assets::Instance().loadFromOrbFancyJSON("orb_fancy.json");
    Assets::Instance().finalizeSpeciesBuffer();

    m_renderer2D = std::make_unique<Renderer2D>(Assets::Instance().getGLProgram("UI"));

    m_imgui = std::make_unique<ImGuiLayer>(m_window);

    changeScene("MENU", std::make_shared<Scene_Menu>(*this));
}

void GameEngine::loadDefaultBindings()
{
    m_actionMap.clear();

    registerAction(sf::Keyboard::Scancode::Enter,   InputAction::Play);
    registerAction(sf::Keyboard::Scancode::P,       InputAction::Pause);
    registerAction(sf::Keyboard::Scancode::Escape,  InputAction::Quit);
    registerAction(sf::Keyboard::Scancode::F,       InputAction::ToggleCursor);     // This is for toggling mouse look on and off.
    registerAction(sf::Keyboard::Scancode::F12,     InputAction::ShowGui);          // This is to toggle ImGUI on and off.
    registerAction(sf::Keyboard::Scancode::A,       InputAction::MoveLeft);
    registerAction(sf::Keyboard::Scancode::D,       InputAction::MoveRight);
    registerAction(sf::Keyboard::Scancode::S,       InputAction::MoveBackward);
    registerAction(sf::Keyboard::Scancode::W,       InputAction::MoveForward);
    registerAction(sf::Keyboard::Scancode::C,       InputAction::Crouch);
    registerAction(sf::Keyboard::Scancode::H,       InputAction::ToggleHeadlight);  // Custom action for toggling headlight state
    registerAction(sf::Keyboard::Scancode::LControl,InputAction::Strafe);           // On foot: hold to turn with A/D instead of strafing
    registerAction(sf::Keyboard::Scancode::Space,   InputAction::Jump);
    registerAction(sf::Keyboard::Scancode::LShift,  InputAction::Sprint);
    registerAction(sf::Keyboard::Scancode::E,       InputAction::Interact);
    registerAction(sf::Keyboard::Scancode::V,       InputAction::SwitchView);
    registerAction(sf::Mouse::Button::Left,         InputAction::LeftClick);
    registerAction(sf::Mouse::Button::Middle,       InputAction::MiddleClick);
    registerAction(sf::Mouse::Button::Right,        InputAction::RightClick);
}

size_t GameEngine::getTotalKeyPresses() const
{
    return m_totalKeyPresses;
}

sf::Keyboard::Scancode GameEngine::getLastKeyPressed() const
{
    return m_lastKeyPressed;
}

std::shared_ptr<Scene> GameEngine::currentScene()
{
    return m_sceneMap[m_currentScene];
}

std::string GameEngine::getPreviousScene() const
{
    return m_previousScene;
}

std::string GameEngine::getOneBeforeThat() const
{
    return m_oneBeforeThat;
}

bool GameEngine::isRunning()
{ 
    return m_running && m_window.isOpen();
}

void GameEngine::registerAction(sf::Keyboard::Scancode inputKey, std::string_view actionName)
{
    m_actionMap[inputKey] = std::string(actionName);
}

void GameEngine::registerAction(sf::Mouse::Button inputButton, std::string_view actionName)
{
    m_mouseActionMap[inputButton] = std::string(actionName);
}

const MouseActionMap& GameEngine::getMouseActionMap() const
{
    return m_mouseActionMap;
}

const ActionMap& GameEngine::getActionMap() const
{
    return m_actionMap;
}

sf::RenderWindow & GameEngine::window()
{
    return m_window;
}

void GameEngine::run()
{
    while (isRunning())
    {
        update();
    }
}
           
void GameEngine::sUserInput()
{
    while (auto event = m_window.pollEvent())
    {
        m_imgui->processEvent(*event);
           
        // this event triggers when the window is closed
        if (event->is<sf::Event::Closed>())
        {
            // Leave through run() so destructors free OpenGL objects before the
            // window and its context go away.
            quit();
            return;
        }
           
        if (const auto* keyPressed = event->getIf<sf::Event::KeyPressed>())
        {
            m_totalKeyPresses++;
            m_lastKeyPressed = keyPressed->scancode;

            const auto& actionMap = getActionMap();
            auto it = actionMap.find(keyPressed->scancode);
            if (it != actionMap.end())
            {
                currentScene()->doAction(Action(it->second, "START"));
            }
        }

        if (const auto* keyPressed = event->getIf<sf::Event::KeyReleased>())
        {
            const auto& actionMap = getActionMap();
            auto it = actionMap.find(keyPressed->scancode);
            if (it != actionMap.end())
            {
                currentScene()->doAction(Action(it->second, "END"));
            }
        }

        // If the mouse is over an ImGui window, don't process this mouse event.
        if (m_imgui->wantsMouse())
            continue;

        // process mouse events
        if (const auto* mb = event->getIf<sf::Event::MouseButtonPressed>())
        {
            const auto& mouseActionMap = getMouseActionMap();
            auto it = mouseActionMap.find(mb->button);
            if (it != mouseActionMap.end())
            {
                currentScene()->doAction(Action(it->second, "START", mb->position));
            }
        }
           
        if (const auto* mb = event->getIf<sf::Event::MouseButtonReleased>())
        {
            const auto& mouseActionMap = getMouseActionMap();
            auto it = mouseActionMap.find(mb->button);
            if (it != mouseActionMap.end())
            {
                currentScene()->doAction(Action(it->second, "END", mb->position));
            }
        }

        if (const auto* mm = event->getIf<sf::Event::MouseMoved>())
        {
            if (m_mouseCaptured) {
                const sf::Vector2f delta(mm->position - sf::Vector2i(m_window.getSize() / 2u));
                if (delta.x != 0 || delta.y != 0) {
                    currentScene()->doAction(Action(InputAction::MouseMove, "LOOK", delta));
                    recenterMouse();
                }
            } else {
                currentScene()->doAction(Action(InputAction::MouseMove, "START",
                                                sf::Vector2i(mm->position.x, mm->position.y)));
            }
        }

        if (const auto* mm = event->getIf<sf::Event::MouseWheelScrolled>())
        {
            const sf::Vector2i mpos(mm->position.x, mm->position.y);
            currentScene()->doAction(Action(InputAction::MouseWheelScroll, "START", mm->delta, mpos));
        }
        if (const auto* resized = event->getIf<sf::Event::Resized>())
        {
            m_window.setActive(true);
            glViewport(0, 0,
                        static_cast<GLsizei>(resized->size.x),
                        static_cast<GLsizei>(resized->size.y));
        }
    }
    if (currentScene() && currentScene()->getHUD())
    {
        sf::Vector2f joystick = currentScene()->getHUD()->getJoystickAxis();
        currentScene()->doAction(Action(InputAction::CameraYawRight, "ANALOG", joystick.x));
        currentScene()->doAction(Action(InputAction::MoveUp, "ANALOG", -joystick.y));
    }
}

void GameEngine::sPadInput()
{
    const PadState before = std::exchange(m_pad, m_readPad());
    for (std::size_t i = 0; i < m_pad.buttons.size(); ++i)
    {
        if (m_pad.buttons[i] == before.buttons[i]) continue;

        // A button may change the scene, so ask for the current one every time
        const std::shared_ptr<Scene> scene = currentScene();
        const PadActionMap& actions = scene->getPadActionMap();
        const auto it = actions.find(static_cast<PadButton>(i));
        if (it != actions.end()) scene->doAction(Action(it->second, m_pad.buttons[i] ? "START" : "END"));
    }
    currentScene()->sPad(m_pad);
}

void GameEngine::recenterMouse()
{
    const sf::Vector2i center(m_window.getSize() / 2u);
#ifdef __APPLE__
    // SFML 3.0 divides the requested position by the Retina scale factor, so the cursor
    // misses the centre and the camera turns forever. Move it directly instead.
    const sf::Vector2i target = m_window.getPosition() + center;
    CGWarpMouseCursorPosition(CGPointMake(target.x, target.y));
#else
    sf::Mouse::setPosition(center, m_window);
#endif
}

void GameEngine::flushInput()
{
    for (auto& [scancode, actionName] : getActionMap())
    {
        currentScene()->doAction(Action(actionName, "END"));
    }
}


void GameEngine::changeScene(const std::string& sceneName, 
    std::shared_ptr<Scene> scene, 
    bool endCurrentScene, 
    bool forceNewScene)
{
    if (scene) // passed in a scene pointer
    {
        m_oneBeforeThat = m_previousScene;
        m_previousScene = m_currentScene;
        if (forceNewScene && m_sceneMap.find(sceneName) != m_sceneMap.end())
        {
            if (m_currentScene == sceneName)
            {
                m_sceneMap[sceneName]->onExit();
            }
            
            m_sceneMap.erase(sceneName); 
        }        
        if (m_sceneMap.find(sceneName) == m_sceneMap.end()) // scene not in scenemap
        {
            m_sceneMap[sceneName] = scene;
        }
    }
    else // didn't pass in scene pointer
    {
        if (m_sceneMap.find(sceneName) == m_sceneMap.end())
        {
            std::cerr << "Warning: Scene does not exist: " << sceneName << std::endl;
            return;
        }
    }

    if (!m_currentScene.empty()) // if we have a current scene, call onExit on it
    {
        auto it = m_sceneMap.find(m_currentScene);
        if (it != m_sceneMap.end())
        {
            it->second->onExit();
        }
    }

    if (endCurrentScene && !m_currentScene.empty())  // if requested to do so, remove current scene from scenemap
    {
        m_sceneMap.erase(m_currentScene);
    }

    m_currentScene = sceneName;

    auto newIt = m_sceneMap.find(m_currentScene);   // call onEnter on new current scene
    if (newIt != m_sceneMap.end())
    {
        flushInput();
        newIt->second->onEnter();
    }
}

void GameEngine::update()
{
    if (!isRunning()) { return; }
    
    if (m_sceneMap.empty()) { return; }
    
    sUserInput();
    if (!isRunning()) { return; }
    sPadInput();
    if (!isRunning()) { return; }

    m_imgui->beginFrame(m_deltaClock.restart(), m_mouseCaptured);

    currentScene()->simulate(m_simulationSpeed);
    currentScene()->sRender();
    m_window.setActive(true);
    m_imgui->render();
    m_window.display();
    waitForNextFrame();
}

void GameEngine::waitForNextFrame()
{
    if (m_framePeriod == m_framePeriod.zero()) return;

    // Counted from the last planned time, so that waking up a little late does not add up
    m_nextFrame = std::max(m_nextFrame + m_framePeriod, std::chrono::steady_clock::now());
    std::this_thread::sleep_until(m_nextFrame);
}

const sf::Clock& GameEngine::getElapsedClock() const
{
    return m_elapsedTime;
}
           
void GameEngine::quit()
{
    m_running = false;
}