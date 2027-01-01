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

    m_bindings.load("controls.json");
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
    Assets::Instance().finalizeSpeciesBuffer();

    m_renderer2D = std::make_unique<Renderer2D>(Assets::Instance().getGLProgram("UI"));

    m_imgui = std::make_unique<ImGuiLayer>(m_window);

    changeScene("MENU", std::make_shared<Scene_Menu>(*this));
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

            if (m_options.isOpen() || !currentScene()->isTyping()) handle(keyPressed->scancode, true);
        }

        if (const auto* keyPressed = event->getIf<sf::Event::KeyReleased>())
        {
            handle(keyPressed->scancode, false);
        }

        // If the mouse is over an ImGui window, don't process this mouse event.
        if (m_imgui->wantsMouse() && !m_options.isOpen())
            continue;

        // process mouse events
        if (const auto* mb = event->getIf<sf::Event::MouseButtonPressed>())
        {
            handle(mb->button, true, mb->position);
        }
           
        if (const auto* mb = event->getIf<sf::Event::MouseButtonReleased>())
        {
            handle(mb->button, false, mb->position);
        }

        if (const auto* mm = event->getIf<sf::Event::MouseMoved>())
        {
            if (m_options.isOpen()) {
                m_options.point(sf::Vector2f(mm->position));
            } else if (m_mouseCaptured) {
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

        if (const auto* mm = event->getIf<sf::Event::MouseWheelScrolled>(); mm && !m_options.isOpen())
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

        handle(static_cast<PadButton>(i), m_pad.buttons[i]);
    }
    currentScene()->sPad(m_options.isOpen() ? PadState{} : m_pad);
}

void GameEngine::handle(const Input& input, bool isDown, sf::Vector2i mouse)
{
    if (m_options.isOpen())
    {
        if (isDown) m_options.press(input, sf::Vector2f(mouse));
        else        m_options.release(input);
        return;
    }

    // It may change the scene, so keep the one that is asked
    const std::shared_ptr<Scene> scene = currentScene();
    const std::string action(scene->actionFor(input));
    if (action.empty()) return;
    if (action != InputAction::Options) scene->doAction(Action(action, isDown ? "START" : "END", mouse));
    else if (isDown)                    openOptions();
}

void GameEngine::openOptions()
{
    if (m_options.isOpen()) return;
    flushInput();
    currentScene()->sPad({});
    if (!m_isPaused)
    {
        m_wasCaptured = m_mouseCaptured;
        currentScene()->onPause();
    }
    m_isPaused = true;
    setMouseCaptured(false);
    m_options.open();
}

void GameEngine::resumeScene()
{
    m_isPaused = false;
    setMouseCaptured(m_wasCaptured);
    currentScene()->onResume();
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
    for (const Bindings::Control& control : m_bindings.controls())
    {
        currentScene()->doAction(Action(control.action, "END"));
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

std::shared_ptr<Scene> GameEngine::scene(const std::string& sceneName) const
{
    const auto found = m_sceneMap.find(sceneName);
    return found != m_sceneMap.end() ? found->second : nullptr;
}

void GameEngine::endScene(const std::string& sceneName)
{
    if (sceneName != m_currentScene) m_sceneMap.erase(sceneName);
}

void GameEngine::update()
{
    if (!isRunning()) { return; }
    
    if (m_sceneMap.empty()) { return; }
    
    sUserInput();
    if (!isRunning()) { return; }
    sPadInput();
    if (!isRunning()) { return; }

    const sf::Time dt = m_deltaClock.restart();
    m_options.update(dt.asSeconds());
    if (m_isPaused && !m_options.isOpen()) resumeScene();

    m_imgui->beginFrame(dt, m_mouseCaptured);

    if (!m_isPaused) currentScene()->simulate(m_simulationSpeed);
    currentScene()->sRender();
    m_window.setActive(true);
    if (m_options.isOpen())
    {
        m_renderer2D->begin(m_window.getSize());
        m_options.draw(*m_renderer2D, m_window.getSize());
        m_renderer2D->end();
    }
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