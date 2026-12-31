#include <GL/glew.h>
#include "scenes/Scene_IC_Camp.h"
#include "core/Assets.h"
#include "core/GameEngine.h"
#include "core/ToGlm.h"
#include "core/WorldCoordinates.hpp"
#include "ecs/EntityManager.hpp"
#include "environment/CharacterControl.h"
#include "environment/EyeBehaviour.h"
#include "environment/Heading.h"
#include "environment/TerrainStreamer.h"
#include "renderer/Camera.h"
#include "renderer/ShaderLocations.h"
#include "renderer/gl/RenderTypes.h"
#include <SFML/Graphics.hpp>
#include <SFML/Graphics/CoordinateType.hpp>
#include <SFML/OpenGL.hpp>
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <fstream>
#include <glm/glm.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <random>

// =========================================================================
// File-Local Static Helper Utilities
// =========================================================================

static sf::Vector3f forwardFromTransform(const CTransform3D& transform)
{
    return Camera::cameraToWorld(sf::Vector3f(0.f, 0.f, -1.f), transform);
}

// =========================================================================
// Namespace Aliases
// =========================================================================

namespace WCH = WorldCoordinates::Hex;

// =========================================================================
// Public Interface
// =========================================================================

Scene_IC_Camp::Scene_IC_Camp(GameEngine& game, const std::string& levelPath)
    : Scene(game)
    , m_levelPath(levelPath)
{
    // While choosing a character. Afterwards the bindings of the engine count
    using Key = sf::Keyboard::Scancode;
    for (const Input& left : { Input(Key::A), Input(Key::Left), Input(PadButton::PadLeft), Input(PadButton::StickLeft) })      registerAction(left, InputAction::MoveLeft);
    for (const Input& right : { Input(Key::D), Input(Key::Right), Input(PadButton::PadRight), Input(PadButton::StickRight) }) registerAction(right, InputAction::MoveRight);
    for (const Input& yes : { Input(Key::Space), Input(Key::Enter), Input(PadButton::A) }) registerAction(yes, InputAction::Play);
    for (const Input& pause : { Input(Key::P), Input(PadButton::View) })                   registerAction(pause, InputAction::Options);
    registerAction(sf::Mouse::Button::Left, InputAction::LeftClick);

    // Always
    for (const Input& leave : { Input(Key::Escape), Input(PadButton::Menu) }) registerAction(leave, InputAction::Quit);
    registerAction(Key::F12, InputAction::ShowGui);

    initSceneConfiguration();
    initGraphicsPipelines();
    initLevelState();
}

Scene_IC_Camp::~Scene_IC_Camp() 
{
    cleanUpGraphicsResources();
}

void Scene_IC_Camp::update() 
{
    // 1. Core Framework Timing Updates
    float currentTime = m_game.getElapsedClock().getElapsedTime().asSeconds();
    float dt = 1.0f / 60.0f;
    if (m_lastFrameTime > 0.0f) {
        dt = std::clamp(currentTime - m_lastFrameTime, 0.0001f, 0.5f);
    }
    m_lastFrameTime = currentTime;

    // 2. Cursor State Bookkeeping
    if (m_cursorMode) {
        m_cachedMousePos   = sf::Mouse::getPosition(m_game.window());
        m_leftMousePressed = sf::Mouse::isButtonPressed(sf::Mouse::Button::Left);
    }

    // 3. Delegate Astronomical Clock Progress Outward
    constexpr float kRealSecondsPerGameHour = 3600.0f;
    Astro::advanceCalendar(dt, kRealSecondsPerGameHour, m_gameTimeOfDay, 
                           m_gameDayOfMonth, m_gameMonth, m_gameYear);

    updateWeather(dt);
    m_clouds->drift(dt, glm::vec2(m_windDirection.x, m_windDirection.y), m_windSpeed);
    m_gusts.update(dt, glm::vec2(m_windDirection.x, m_windDirection.y), m_windSpeed);
    const sf::Vector3f cameraPos = m_entityManager.getTransform(m_camera).pos;
    m_waterSurface->update(dt, glm::vec2(m_windDirection.x, m_windDirection.y), m_windSpeed, { cameraPos.x, cameraPos.z });
    // Only land as near as the shore map reaches counts, not what loads along the horizon
    const auto& loaded = m_terrainStreamer->getActiveSliceUniforms();
    int landNearby = 0;
    for (int row = 2; row <= 6; ++row)
        for (int col = 2; col <= 6; ++col)
            landNearby += loaded[row * WorldCoordinates::Square::kVisibleGridDim + col];
    m_waterSurface->followShore({ cameraPos.x, cameraPos.z }, [this](float x, float z) { return heightAt(x, z); }, m_seaLevel, landNearby);

    // 4. Systems Phase Updates
    sMovement(dt);
    m_onFoot->sGaitAndFootsteps(dt);
    
    sf::Vector3f playerPos = m_entityManager.getTransform(m_player).pos;
    m_terrainStreamer->update({playerPos.x, playerPos.z});
    placeWaitingProps();
    m_placedProps->placeWaitingBridges();
    m_ribbons->placeWaiting();
    updateWildPlants();
    m_vehicles->placeWaitingVehicles({ m_homeLocationXZ.x, m_homeLocationXZ.y });
    
    m_entityManager.sUpdateTransformVectors();
    updateCamera(dt);
    updateStudio();
    updateAnimals(dt);
    updateFigures(dt);
    updateSeaSounds(dt);
    updateHUDData();
    updateAstronomySystem();
    m_orbPass->update(m_entityManager, m_entityManager.getTransform(m_player), m_shadowSunDirection);
    
    m_hud->update(m_game.window(), m_hudData);
    if (m_showGUI) {
        m_overlay->draw();
    }

    // 5. Diagnostics Meter Trackers
    m_fpsFrameCount++;
    if (m_fpsClock.getElapsedTime().asSeconds() >= 0.5f) {
        m_fps = float(m_fpsFrameCount) / m_fpsClock.restart().asSeconds();
        m_fpsFrameCount = 0;
    }

    // 6. Terminal Entity Pipeline Update (Synchronize creation/deletions at the frame boundary)
    m_entityManager.update();
}

std::string_view Scene_IC_Camp::actionFor(const Input& input) const
{
    if (m_studio && input == Input(sf::Keyboard::Scancode::Enter)) return InputAction::Describe;
    if (m_select || !Bindings::reservedFor(input).empty()) return Scene::actionFor(input);
    const std::string_view action = m_game.bindings().actionOf(input, place());
    const bool isPad = std::holds_alternative<PadButton>(input);
    return isPad && action == InputAction::Brake ? std::string_view{} : action; // sPad() knows how far it is pulled
}

Bindings::Place Scene_IC_Camp::place() const
{
    if (!m_ride || !m_ride->isRiding()) return Bindings::Place::Foot;
    return m_ride->flownVehicle() != nullptr ? Bindings::Place::Aeroplane : Bindings::Place::Vehicle;
}

void Scene_IC_Camp::updateHeldButtons(float dt)
{
    CInput& input = m_entityManager.getInput(m_player);

    // A button may do something else after climbing in or out, and then nobody would notice that it is let go
    const bool rides = m_ride->isRiding();
    if (rides != m_wasRiding) input.special = input.focus = input.brake = input.behind = input.rudderLeft = input.rudderRight = input.keepsRunning = false;
    m_wasRiding = rides;

    // Turning round, the stick passes through the middle
    constexpr float STANDING = 0.2f, STILL = 0.1f; // Seconds, share of the stick
    input.standing = input.course().length() > STILL ? 0.0f : input.standing + dt;
    if (input.standing > STANDING) input.keepsRunning = false;
}

void Scene_IC_Camp::playNextCharacter()
{
    if (!m_played->playsCharacter() || m_ride->isRiding()) return;
    const auto& kinds = m_orbs->fancyMovements();
    int next = m_played->kind();
    do next = (next + 1) % static_cast<int>(kinds.size());
    while (kinds[next].flight != OrbFlight::None); // Not to be played

    // The camera stays where it is
    const FollowCamera kept = m_played->m_followCamera;
    becomeCharacter(next);
    m_played->m_followCamera = kept;
}

void Scene_IC_Camp::steerCharacter(float dt)
{
    const bool flies = m_ride->isRiding() && m_ride->vehicle().build().flies;
    m_ride->steerCharacter(looked(m_entityManager.getInput(m_player), dt, flies), m_game.bindings().feel, dt);
}

sf::Vector2f Scene_IC_Camp::looked(const CInput& input, float dt, bool flies) const
{
    constexpr float SENSITIVITY = 0.002f; // Radians per pixel
    const Bindings::Feel& feel = m_game.bindings().feel;
    sf::Vector2f way = input.mouseDelta * feel.mouse + input.look * (feel.stick * dt / SENSITIVITY);
    if (flies ? feel.flipsFlying : feel.flipsLook) way.y = -way.y;
    return way;
}

void Scene_IC_Camp::onPause()
{
    onExit(); // Silence
}

void Scene_IC_Camp::onResume()
{
    m_lastFrameTime = 0.0f;
    m_entityManager.getInput(m_player).mouseDelta = { 0.0f, 0.0f };
}

void Scene_IC_Camp::sPad(const PadState& pad)
{
    auto& input = m_entityManager.getInput(m_player);
    if (m_select || m_cursorMode)
    {
        input.stick = input.look = input.flying = input.glancing = { 0.0f, 0.0f };
        input.pedals = 0.0f;
        input.hurry  = false;
        return;
    }

    // Gentle near the middle for aiming, and quick at the rim
    constexpr float TURNING = 2.8f, TILTING = 1.6f, HURRYING = 0.3f; // Radians per second, share of the trigger
    const float push = pad.right.length();
    input.stick  = { pad.left.x, -pad.left.y };
    input.look   = { pad.right.x * push * TURNING, pad.right.y * push * TILTING };
    const Bindings::Feel& feel = m_game.bindings().feel;
    if (!m_ride->isRiding() && !feel.orbits && feel.leftTurns)
    {
        // Every direction by itself, so that going ahead does not make it turn faster.
        // Turning while going ahead does not slow it down either: a corner of the stick is all the way ahead
        const float most  = std::max(std::abs(pad.left.x), std::abs(pad.left.y));
        const float ahead = most > 0.0f ? -pad.left.y * pad.left.length() / most : 0.0f;
        input.stick = { pad.right.x, ahead };
        input.look  = { pad.left.x * std::abs(pad.left.x) * TURNING, pad.right.y * std::abs(pad.right.y) * TILTING };
    }
    const bool  flies = m_ride->flownVehicle() != nullptr;
    const float gas   = m_game.bindings().pulled(InputAction::Sprint, pad, place());
    input.pedals   = gas - m_game.bindings().pulled(InputAction::Brake, pad, place());
    input.hurry    = gas > HURRYING;
    input.flying   = input.glancing = { 0.0f, 0.0f };
    if (!flies) return;

    // Gentle near the middle here as well
    const auto  eased = [](float way) { return way * (0.4f + 0.6f * way * way); };
    const float back  = m_game.bindings().feel.pullsUp ? pad.left.y : -pad.left.y;
    input.flying   = { eased(pad.left.x), eased(back) };
    input.glancing = pad.right;
    input.stick    = input.look = { 0.0f, 0.0f };
    const bool steers = m_game.bindings().pulled(InputAction::RudderLeft, pad, place()) + m_game.bindings().pulled(InputAction::RudderRight, pad, place()) > 0.0f;
    if (steers || input.pedals != 0.0f || input.flying != sf::Vector2f() || input.glancing != sf::Vector2f()) m_ride->flyByHand();
}

void Scene_IC_Camp::sDoAction(const Action& action) 
{
    auto& input = m_entityManager.getInput(m_player);

    if (m_select && action.name() != InputAction::Quit && action.name() != InputAction::ShowGui)
    {
        doSelectAction(action);
        return;
    }

    if (action.type() == "ANALOG") {
        if (action.name() == InputAction::CameraYawRight) {
            input.xAxis = action.value();
        } else if (action.name() == InputAction::MoveUp) {
            input.yAxis = action.value();
        }
    }

    if (action.type() == "LOOK") {
        input.mouseDelta = action.delta();
    }

    if (action.type() == "START") {
        if (action.name() == InputAction::Quit) {
            if (m_game.isMouseCaptured()) {
                m_game.setMouseCaptured(false);
            }
            m_game.changeScene("MENU", nullptr, false, false);
        }
        else if (action.name() == InputAction::ToggleCursor) {
            m_game.setMouseCaptured(!m_game.isMouseCaptured());
            m_cursorMode = !m_game.isMouseCaptured();
            m_entityManager.getInput(m_player).mouseDelta = {0.f, 0.f};
            m_game.recenterMouse();
        }
        else if (action.name() == InputAction::TakePhoto) { m_photos.press(); }
        else if (action.name() == InputAction::Describe && m_studio)
        {
            m_studio->open();
            m_entityManager.getInput(m_player) = CInput(); // Nobody walks on while they write
            m_game.setMouseCaptured(false);
            m_cursorMode = true;
        }
        else if (m_cursorMode) { return; }
        else if (action.name() == InputAction::MoveForward)  { input.forward  = true; }
        else if (action.name() == InputAction::MoveBackward) { input.backward = true; }
        else if (action.name() == InputAction::MoveLeft)     { input.left     = true; }
        else if (action.name() == InputAction::MoveRight)    { input.right    = true; }
        else if (action.name() == InputAction::Strafe)       { input.strafe   = true; }
        else if (action.name() == InputAction::Jump)         { input.jump     = true; }
        else if (action.name() == InputAction::Crouch)       { input.crouch   = true; }
        else if (action.name() == InputAction::Brake)        { input.brake    = true; }
        else if (action.name() == InputAction::RudderLeft)   { input.rudderLeft  = true; }
        else if (action.name() == InputAction::RudderRight)  { input.rudderRight = true; }
        else if (action.name() == InputAction::LookBehind)   { input.behind      = true; }
        else if (action.name() == InputAction::Sprint)       { input.sprint   = true; }
        else if (action.name() == InputAction::Special)      { input.special  = true; }
        else if (action.name() == InputAction::Focus)        { input.focus    = true; }
        else if (action.name() == InputAction::KeepRunning)  { input.keepsRunning = !input.keepsRunning; input.standing = 0.0f; }
        else if (action.name() == InputAction::Recentre)     { if (m_played->playsCharacter()) m_played->m_followCamera.recentre(m_played->m_characterControl.heading()); }
        else if (action.name() == InputAction::NextCharacter) { playNextCharacter(); }
        else if (action.name() == InputAction::Interact) {
            // Holding the key down may repeat it. A driver opens gates from the seat
            if (!input.interact) !m_ride->isRiding() ? m_ride->useVehicle() || useGate() : useGate() || m_ride->useVehicle();
            input.interact = true;
        }
        else if (action.name() == InputAction::SwitchView) {
            if (m_ride->isRiding()) m_ride->switchView();
            else if (m_played->playsCharacter()) leaveCharacter();
            else                  becomeCharacter(m_played->kind());
        }
        else if (action.name() == InputAction::MouseWheelScroll) { m_played->m_followCamera.zoom(action.scrollDelta()); }
        else if (action.name() == InputAction::CameraCloser)  { m_played->m_followCamera.zoom(1.0f); }
        else if (action.name() == InputAction::CameraFurther) { m_played->m_followCamera.zoom(-1.0f); }
        else if (action.name() == InputAction::ShowGui)      { m_showGUI = !m_showGUI; }
        else if (action.name() == InputAction::ToggleMap)     { m_isMapLarge = !m_isMapLarge; }
        else if (action.name() == InputAction::ToggleHeadlight) {
            if (m_headlightState == HeadlightState::Off) {
                m_headlightState = HeadlightState::On;
            } else if (m_headlightState == HeadlightState::On) {
                m_headlightState = HeadlightState::Auto;
            } else {
                m_headlightState = HeadlightState::Off;
            }
        }
    }

    else if (action.type() == "END") {
        if      (action.name() == InputAction::MoveForward)  { input.forward  = false; }
        else if (action.name() == InputAction::MoveBackward) { input.backward = false; }
        else if (action.name() == InputAction::MoveLeft)     { input.left     = false; }
        else if (action.name() == InputAction::MoveRight)    { input.right    = false; }
        else if (action.name() == InputAction::Strafe)       { input.strafe   = false; }
        else if (action.name() == InputAction::Jump)         { input.jump     = false; }
        else if (action.name() == InputAction::Crouch)       { input.crouch   = false; }
        else if (action.name() == InputAction::Brake)        { input.brake    = false; }
        else if (action.name() == InputAction::RudderLeft)   { input.rudderLeft  = false; }
        else if (action.name() == InputAction::RudderRight)  { input.rudderRight = false; }
        else if (action.name() == InputAction::LookBehind)   { input.behind      = false; }
        else if (action.name() == InputAction::Sprint)       { input.sprint   = false; }
        else if (action.name() == InputAction::Interact)     { input.interact = false; }
        else if (action.name() == InputAction::Special)      { input.special  = false; }
        else if (action.name() == InputAction::Focus)        { input.focus    = false; }
    }
}

void Scene_IC_Camp::onEnter() 
{
    m_lastFrameTime = 0.0f; // It stood still meanwhile
    m_entityManager.getInput(m_player).mouseDelta = {0.f, 0.f};
    sf::Vector2u size = m_game.window().getSize();
    m_game.setMouseCaptured(!m_select); // It points at the characters while choosing one
    m_cursorMode = false;
    if (m_studio) m_studio->close();

    m_game.window().setActive(true); 
    
    m_cameraConfig.VIEWPORT_WIDTH  = size.x;
    m_cameraConfig.VIEWPORT_HEIGHT = size.y;
    
    m_gBuffer->useSize(size.x, size.y);
    
    auto& cameraData = m_entityManager.getCamera(m_camera);
    cameraData.aspectRatio = float(size.x) / float(size.y);
    cameraData.viewportSize = size;
}

void Scene_IC_Camp::onExit() 
{
    m_seaSounds->pause();
    Assets::Instance().getSound("Engine").stop(); // Starts again by itself
}

void Scene_IC_Camp::onEnd() 
{
}

HUD* Scene_IC_Camp::getHUD() const
{
    return m_hud.get();
}

Topography::TerrainContext Scene_IC_Camp::getTerrainContext() const 
{
    return Topography::TerrainContext {
        m_terrainStreamer.get(),
        m_topdownWorldMin,
        m_topdownWorldSize,
    };
}

void Scene_IC_Camp::initSceneConfiguration() 
{
    m_topdownWorldMin   = { 0.f, 0.f };
    m_topdownWorldSize  = { Topography::BASE_SIZE, Topography::BASE_SIZE };
    m_gridColour        = Theme::color("tarmac");

    sf::Vector2u windowSize        = m_game.window().getSize();
    m_cameraConfig.VIEWPORT_WIDTH  = windowSize.x;
    m_cameraConfig.VIEWPORT_HEIGHT = windowSize.y;
}

void Scene_IC_Camp::initGraphicsPipelines() 
{
    glGenVertexArrays(1, &m_fullscreenVAO);
    m_gBuffer = std::make_unique<GBuffer>(m_cameraConfig.VIEWPORT_WIDTH, m_cameraConfig.VIEWPORT_HEIGHT);
    m_lightingPass = std::make_unique<LightingPass>();
    m_skyPass = std::make_unique<SkyPass>();
    m_oceanPass = std::make_unique<OceanPass>();
    m_shadowMaps = std::make_unique<ShadowMaps>();
    m_ambientOcclusion = std::make_unique<AmbientOcclusion>(m_gBuffer->width(), m_gBuffer->height());
    initUBOs();
    m_clouds = std::make_unique<Clouds>(m_cameraConfig.VIEWPORT_WIDTH, m_cameraConfig.VIEWPORT_HEIGHT);
    m_waterSurface = std::make_unique<WaterSurface>();
    m_splashes = std::make_unique<Splashes>();
    m_seaSounds = std::make_unique<SeaSounds>();
}

void Scene_IC_Camp::initLevelState() 
{
    m_minimap = std::make_unique<Minimap>(loadMapLook("./minimap.json"));

    loadLevel(m_levelPath);
    m_overlay = std::make_unique<Overlay>(Overlay::Parts{
        .entities = m_entityManager, .player = m_player, .camera = m_camera, .orbs = *m_orbs, .animals = *m_animals, .played = *m_played,
        .ambientOcclusion = *m_ambientOcclusion, .seaSounds = *m_seaSounds, .weather = m_weather, .windSpeed = m_windSpeed,
        .windDirection = m_windDirection, .cloudCover = m_cloudCover,
        .date = { .timeOfDay = m_gameTimeOfDay, .year = m_gameYear, .month = m_gameMonth, .day = m_gameDayOfMonth, .latitude = m_latitude, .longitude = m_longitude },
        .sky = m_astroState, .fps = m_fps, .mouse = m_cachedMousePos, .home = m_homeLocation3D,
        .becomeCharacter = [this](int kind) { becomeCharacter(kind); },
        .changeDate      = [this] { updateAstronomySystem(); updateShadowSun(); },
        .playerFace      = [this] { return playerFace(); },
        .screenToWorld   = [this](sf::Vector2i pixel) { return screenToWorld(pixel); } });
    spawnPlayer();
    spawnCamera();
    const sf::Vector2i start(m_playerConfig.POSITION_X, m_playerConfig.POSITION_Z);
    m_orbs->spawnDebugOrbs(12000, start);
    m_orbs->spawnDebugFancy(m_wanderingFancies, start);
    m_placedProps->loadProps(m_propsPath, m_fencesPath, m_plantKinds);
    placeWaitingProps();
    if (m_startsAsCharacter) becomeCharacter(m_played->kind());
    if (m_select) m_curtain = 1.0f; // Until the land has loaded
    m_entityManager.update();
    m_orbPass = std::make_unique<OrbPass>();
    m_orbPass->update(m_entityManager, m_entityManager.getTransform(m_player), m_shadowSunDirection);

    m_terrainPass = std::make_unique<TerrainPass>();
    buildHud();
    
    updateHUDData();
    updateAstronomySystem();

    m_game.setMouseCaptured(!m_select);
    m_cursorMode = false;
}

void Scene_IC_Camp::cleanUpGraphicsResources() 
{
    m_gBuffer.reset();
    m_shadowMaps.reset();
    m_ambientOcclusion.reset();

    m_skyPass.reset();
    m_minimap.reset();

    if (m_cameraUBO != 0) {
        glDeleteBuffers(1, &m_cameraUBO);
        m_cameraUBO = 0;
    }
    if (m_envUBO != 0) {
        glDeleteBuffers(1, &m_envUBO);
        m_envUBO = 0;
    }
    if (m_atmoUBO != 0) {
        glDeleteBuffers(1, &m_atmoUBO);
        m_atmoUBO = 0;
    }

    m_placedProps.reset();
    m_ribbons.reset();
    m_figures.reset();
    m_animals.reset();
    m_wildPlants.reset();
    m_terrainPass.reset();
    m_clouds.reset();
    m_waterSurface.reset();
    m_splashes.reset();
    if (m_fullscreenVAO != 0) {
        glDeleteVertexArrays(1, &m_fullscreenVAO);
        m_fullscreenVAO = 0;
    }

    m_orbPass.reset();

    if (m_blitVAO != 0) {
        glDeleteVertexArrays(1, &m_blitVAO);
        m_blitVAO = 0;
    }
    if (m_blitVBO != 0) {
        glDeleteBuffers(1, &m_blitVBO);
        m_blitVBO = 0;
    }

    m_lightingPass.reset();
    m_oceanPass.reset();
}

void Scene_IC_Camp::sRender() 
{
    // 2. SETUP UNIFORM BUFFERS
    auto& window = m_game.window();
    auto& transform = m_entityManager.getTransform(m_camera);
    auto& camData = m_entityManager.getCamera(m_camera);

    CameraBlock cb;
    cb.view             = glm::make_mat4(Camera::getViewMatrix(transform).data());
    cb.proj             = glm::make_mat4(Camera::getProjectionMatrix(camData).data());
    cb.viewProj         = cb.proj * cb.view;
    cb.invViewProj      = glm::inverse(cb.viewProj);
    cb.cameraPos        = toGLMVec3(transform.pos);
    cb.fovY             = camData.fovY;
    cb.cameraForward    = toGLMVec3(Camera::getForward(transform));
    cb.aspectRatio      = camData.aspectRatio;    
    cb.cameraRight      = toGLMVec3(Camera::getRight(transform));
    cb.cameraHeight     = getCameraHeightAboveGround(transform.pos);
    cb.cameraUp         = toGLMVec3(Camera::getUp(transform));
    cb.farPlane         = camData.farPlane;
    cb.viewportSize     = glm::vec2(camData.viewportSize.x, camData.viewportSize.y);
    cb.nearPlane        = camData.nearPlane;
    cb._padding         = 0.0f;
    
    EnvironmentBlock eb{};
    eb.sunColor         = toGLMVec4(m_astroState.sunColor);
    eb.sunDirection     = toGLMVec3(m_astroState.sunDirection);
    eb.ambientStrength  = m_sunIntensity;
    eb.moonDirection    = toGLMVec3(m_astroState.moonDirection);
    eb.skyExposure      = 5.0f;
    eb.windDirection    = glm::vec2(m_windDirection.x, m_windDirection.y);
    eb.windSpeed        = m_windSpeed;
    const Astro::Eclipse& eclipse = m_astroState.eclipse;
    eb.sunVisible       = eclipse.sunVisible;
    eb.moonNorth        = m_astroState.moonNorth;
    eb.daylight         = eclipse.daylight;
    eb.earthShadow      = eclipse.earthShadow;
    eb.umbraRadius      = eclipse.umbraRadius;
    eb.penumbraRadius   = eclipse.penumbraRadius;
    eb.sunDiscRadius    = eclipse.sunRadius;
    eb.sunMoonNear      = eclipse.sunMoonNear;
    eb.cloudCover       = m_cloudCover;
    eb.cloudOffset      = m_clouds->offset();
    eb.cloudShadowCentre = Clouds::shadowCentre(cb.cameraPos, glm::normalize(eb.sunDirection));
    eb.cloudRise        = m_clouds->rise();
    eb.windFlutter      = m_gusts.flutter();
    eb.gustOffset       = m_gusts.offset();

    AtmosphereBlock ab;
    ab.fogColorDay      = glm::vec4(0.7f, 0.8f, 1.0f, 1.0f);
    ab.fogColorNight    = glm::vec4(0.02f, 0.02f, 0.05f, 1.0f);
    ab.fogDensity       = 0.0002f;
    ab.fogBaseHeight    = 1.0f;
    ab.fogHeightFalloff = 0.005f;
    ab._padding         = 0.0f;

    glBindBuffer(GL_UNIFORM_BUFFER, m_atmoUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(AtmosphereBlock), &ab);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    glBindBuffer(GL_UNIFORM_BUFFER, m_envUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(EnvironmentBlock), &eb);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    glBindBuffer(GL_UNIFORM_BUFFER, m_cameraUBO);
    glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof(CameraBlock), &cb);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    // ==========================================
    // 3. EXECUTE RENDERING PASSES
    // ==========================================

    m_gBuffer->begin();

    // --- Terrain ---
    sf::Vector2i hex(-1, -1);
    if (m_cursorMode && !isTyping()) {
        sf::Vector3f worldPos = screenToWorld(m_cachedMousePos);
        hex = WCH::worldToHex(worldPos.x, worldPos.z);
    }
    m_terrainPass->render(transform, camData, *m_terrainStreamer, m_seaLevel, m_coverKinds,
                          { .isCursor = m_cursorMode && !isTyping(), .isDrawn = m_overlay->m_drawHexGrid, .size = m_hexSize, .hovered = hex, .colour = m_gridColour });

    // --- Orb Creature ---
    m_orbPass->renderCreatures();

    // --- Orb Fancy ---
    m_orbPass->renderFancies(m_ride->hiddenDriver());

    // --- Props ---
    renderProps();

    // --- Shadow Pass ---
    m_shadowMaps->render(transform, camData, m_shadowSunDirection, *m_terrainStreamer, m_terrainPass->patches(),
                         [this](int cascade) { drawShadowCasters(cascade); });

    // --- Ambient Occlusion ---
    m_ambientOcclusion->render(m_gBuffer->normals(), m_gBuffer->depth(), m_gBuffer->width(), m_gBuffer->height(), m_fullscreenVAO);

    // --- Clouds ---
    m_clouds->render(m_gBuffer->depth(), m_fullscreenVAO);

    // --- Sky for the Sea to Reflect ---
    m_skyPass->renderMap(*m_waterSurface, m_astroState, *m_clouds, m_fullscreenVAO);
    const auto& eye = m_entityManager.getTransform(m_camera).pos;
    m_splashes->renderMap({ eye.x, eye.z });

    // --- Sky Pass ---
    m_skyPass->render(window.getSize(), m_astroState, *m_clouds, m_fullscreenVAO);

    // --- Deferred Lighting Pass ---
    if (m_overlay->m_debugShowSSAOBlur)
    {
        blitToScreen(m_ambientOcclusion->texture());
    } else
    {
        m_lightingPass->render(window.getSize(), *m_gBuffer, *m_shadowMaps, m_ambientOcclusion->texture(), *m_clouds,
                               underwaterEye(isCameraUnderwater()), m_nightAmbientFloor, headlamp());

        // --- Ocean Pass ---
        // Relies on the depth that the lighting leaves behind
        const bool isUnderwater = isCameraUnderwater();
        m_oceanPass->begin({ .camTransform = transform, .camData = camData, .seaLevel = m_seaLevel,
                             .underwaterEye = underwaterEye(isUnderwater), .nightAmbientFloor = m_nightAmbientFloor,
                             .cabins = nearestCabins(), .depth = m_gBuffer->depth(), .shadowMaps = *m_shadowMaps,
                             .water = *m_waterSurface, .clouds = *m_clouds, .splashes = *m_splashes, .terrain = *m_terrainStreamer });
        if (!isUnderwater) m_splashes->drawDrops(m_nightAmbientFloor);
        renderGlass();
        m_oceanPass->end();
    }

    // --- HUD / UI Pass ---
    const sf::Vector2u windowSize = window.getSize();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    m_game.renderer2D().begin(windowSize);
    if (m_select) m_select->draw(m_game.renderer2D(), windowSize, cb.viewProj);
    else          m_hud->render(m_game.renderer2D(), windowSize);
    if (m_curtain > 0.0f)
    {
        sf::RectangleShape curtain{ sf::Vector2f(windowSize) };
        curtain.setFillColor(sf::Color(0, 0, 0, static_cast<std::uint8_t>(glm::smoothstep(0.0f, 1.0f, m_curtain) * 255.0f)));
        m_game.renderer2D().draw(curtain);
    }
    drawFpsCounter();
    m_game.renderer2D().end();

    m_photos.update(m_game.renderer2D(), windowSize,
                    { .player = toGLMVec3(m_entityManager.getTransform(m_player).pos), .camera = cb.cameraPos, .forward = cb.cameraForward });
}

// =========================================================================
// Movement & Physics
// =========================================================================

void Scene_IC_Camp::sMovement(float dt)
{
    // 1. Process Player Input specifically (Single-threaded)
    updateHeldButtons(dt);
    if (m_select)
    {
        updateSelect(dt);
    }
    else if (m_played->playsCharacter())
    {
        steerCharacter(dt);
    }
    else if (m_entityManager.hasTransform(m_player))
    {
        m_onFoot->handlePlayerMovement(looked(m_entityManager.getInput(m_player), dt), dt);
    }

    // 2. Orbs. Those near the player are left to the physics; the rest bob in place
    m_collision.clearMovers();
    const auto nearby = m_orbs->bobAndJoin(dt, m_ride->isRiding() ? std::optional(m_played->character()) : std::nullopt);

    updateGates(dt);
    updateOrbPhysics(dt);
    if (m_played->playsCharacter() && !m_ride->isRiding()) m_ride->followCharacter();
    updateSplashes(dt);
    updateOrbEyes(dt);

    const bool shoves = m_ride->isRiding() && m_ride->vehicle().build().shovesOrbs; // They do not stop it
    for (const bool fancy : { false, true })
    {
        for (const SoAEntityHandle orb : nearby[fancy])
            if (!m_ride->isRider(orb) && !shoves) m_orbs->addOrbCollider(orb, fancy);
    }
    m_vehicles->updateVehicles(dt);
    if (m_ride->isRiding() && dt > 0.0f) m_ride->carryRider(dt);

    // 3. Whoever is on foot. Otherwise the player goes where the character goes
    m_onFoot->moveBodies(!m_played->playsCharacter() && !m_select, dt);
}

namespace {
constexpr float HEADLAMP_INTENSITY = 2.0f;
}

void Scene_IC_Camp::becomeCharacter(int kind)
{
    if (m_played->playsCharacter()) leaveCharacter();

    const CTransform3D    player    = m_entityManager.getTransform(m_player);
    const SoAEntityHandle character = m_orbs->addCharacter(kind, player.pos, Heading::of(player.orientation()));
    m_figures->dress(character);
    m_entityManager.getTransform(character).velocity = player.velocity;
    playAs(character, kind);
}

void Scene_IC_Camp::playAs(SoAEntityHandle character, int kind)
{
    m_onFoot->giveUp();
    m_played->playAs(character, kind, m_figures->movesOf(kind));
    m_played->m_followCamera.place(m_ride->characterSubject(), Heading::facing(m_played->m_characterControl.heading()));
}

void Scene_IC_Camp::leaveCharacter()
{
    if (!m_played->playsCharacter() || m_ride->isRiding()) return;
    m_played->leaveCharacter();
}

bool Scene_IC_Camp::isDirected(SoAEntityHandle e) const
{
    if (m_played->playsCharacter() && e == m_played->character()) return true;
    if (!m_select) return false;
    return std::ranges::any_of(m_select->candidates(), [&](const auto& candidate) { return candidate.entity == e; });
}

void Scene_IC_Camp::beginSelect()
{
    const sf::Vector3f& start = m_entityManager.getTransform(m_player).pos;
    if (!m_land->isLoaded(start.x, start.z)) return;
    const glm::vec2 centre(start.x, start.z);
    const float     ground = heightAt(start.x, start.z);

    // Which way they face: on level ground, with nothing in front of them, and lit a little from the side
    constexpr int   WAYS = 16;
    constexpr float FROM_THE_SUN = 0.6f; // Radians
    const glm::vec3 sun = toGLMVec3(m_astroState.sunDirection);
    glm::vec2 towards(0.0f, 1.0f);
    float     best = -std::numeric_limits<float>::max();
    for (int i = 0; i < WAYS; ++i)
    {
        const float     angle = glm::two_pi<float>() * static_cast<float>(i) / WAYS;
        const glm::vec2 way(std::sin(angle), std::cos(angle)), side(way.y, -way.x);
        const auto      height = [&](glm::vec2 offset) { return heightAt(centre.x + offset.x, centre.y + offset.y) - ground; };

        float score = -std::abs(height(way * CharacterSelect::DISTANCE)) - 2.0f * std::abs(height(side * 2.0f) - height(-side * 2.0f));
        if (sun.y > 0.0f) score -= std::abs(std::abs(std::remainder(std::atan2(sun.x, sun.z) - angle, glm::two_pi<float>())) - FROM_THE_SUN);
        for (float ahead = -3.0f; ahead <= CharacterSelect::DISTANCE + 1.0f; ahead += 0.7f)
            for (float across = -2.8f; across <= 2.8f; across += 0.7f)
            {
                const glm::vec2 offset = way * ahead + side * across;
                bool blocked = false;
                m_collision.forEachPropContact({ centre.x + offset.x, ground + height(offset) + 0.6f, centre.y + offset.y }, 0.45f,
                                               [&](const glm::vec3&, float, float) { blocked = true; });
                if (blocked) score -= 1.0f;
            }
        if (score > best) { best = score; towards = way; }
    }

    // Wandering orbs should not stand in the picture
    constexpr float ROOM = 9.0f; // Metres
    std::vector<SoAEntityHandle> inTheWay;
    for (const char* tag : { "orb", "orbFancy" })
        for (const SoAEntityHandle e : m_entityManager.getEntities(tag))
        {
            const sf::Vector3f& pos = m_entityManager.getTransform(e).pos;
            if (glm::distance(glm::vec2(pos.x, pos.z), centre + towards * 2.0f) < ROOM) inTheWay.push_back(e);
        }
    for (const SoAEntityHandle e : inTheWay) m_orbs->removeCharacter(e);

    // The first one in the file goes in the middle, and the others to either side in turn
    const Assets& assets = Assets::Instance();
    std::vector<CharacterSelect::Candidate> line;
    for (int kind = 0; kind < assets.getOrbFancyUBO().count(); ++kind)
    {
        if (assets.getOrbFancyTitle(kind).empty()) continue;
        CharacterSelect::Candidate candidate;
        candidate.kind     = kind;
        candidate.name     = assets.getOrbFancyTitle(kind);
        candidate.nickname = assets.getOrbFancyNickname(kind);
        candidate.control.settings = m_figures->movesOf(kind);
        line.insert(line.size() % 2 == 1 ? line.begin() : line.end(), std::move(candidate));
    }
    m_select->begin(std::move(line), { centre.x, ground, centre.y }, towards);
    for (auto& candidate : m_select->candidates())
    {
        const glm::vec2 spot = candidate.spot;
        candidate.entity = m_orbs->addCharacter(candidate.kind, { spot.x, heightAt(spot.x, spot.y), spot.y }, towards);
        m_figures->dress(candidate.entity);
    }
    m_entityManager.getTransform(m_player).setOrientation(Heading::facing(-towards));
}

void Scene_IC_Camp::updateSelect(float dt)
{
    if (!m_select->hasBegun())
    {
        beginSelect();
        return;
    }
    m_select->update(dt);

    if (m_select->isConfirmed() && m_curtain >= 1.0f)
    {
        // Out of sight, the others leave and the camera goes to its place
        const auto picked = m_select->candidates()[m_select->chosen()];
        for (const auto& candidate : m_select->candidates())
            if (!(candidate.entity == picked.entity)) m_orbs->removeCharacter(candidate.entity);
        m_select.reset();

        playAs(picked.entity, picked.kind);
        m_game.setMouseCaptured(true);
        m_game.recenterMouse();
        m_entityManager.getInput(m_player) = CInput();
        return;
    }

    auto& candidates = m_select->candidates();
    for (int i = 0; i < static_cast<int>(candidates.size()); ++i)
    {
        const int body = m_entityManager.getOrb(candidates[i].entity).body;
        if (body < 0) continue;
        const glm::vec3 place = m_orbs->physics().bodies()[body].position;
        candidates[i].control.update(m_orbs->physics(), body, m_select->wish(i, place), toGLMVec3(normalAt(place.x, place.z)), seaAt(place.x, place.z), dt);
    }
}

glm::mat4 Scene_IC_Camp::cameraMatrix()
{
    return glm::make_mat4(Camera::getProjectionMatrix(m_entityManager.getCamera(m_camera)).data())
         * glm::make_mat4(Camera::getViewMatrix(m_entityManager.getTransform(m_camera)).data());
}

void Scene_IC_Camp::doSelectAction(const Action& action)
{
    if (action.type() != "START" || !m_select->hasBegun()) return;

    const auto pointed = [&]
    {
        return m_select->at(sf::Vector2f(action.pos()), m_game.window().getSize(), cameraMatrix());
    };
    if      (action.name() == InputAction::MoveLeft)  m_select->step(-1);
    else if (action.name() == InputAction::MoveRight) m_select->step(1);
    else if (action.name() == InputAction::Jump || action.name() == InputAction::Play) m_select->confirm();
    else if (action.name() == InputAction::MouseMove) m_select->choose(pointed()); // Nobody there changes nothing
    else if (action.name() == InputAction::LeftClick && pointed() >= 0)
    {
        m_select->choose(pointed());
        m_select->confirm();
    }
}

void Scene_IC_Camp::updateOrbPhysics(float dt)
{
    m_orbs->updateOrbPhysics(dt, playerAmongOrbs());
}

OrbPhysics::Player Scene_IC_Camp::playerAmongOrbs()
{
    const auto& t      = m_entityManager.getTransform(m_player);
    const auto& stance = m_entityManager.getPhysics(m_player);
    OrbPhysics::Player player{
        .feet    = { t.pos.x, t.pos.y, t.pos.z },
        .radius  = stance.colliderRadius,
        .height  = stance.isCrouching ? stance.crouchHeight : stance.standingHeight,
        .walking = { t.velocity.x, t.velocity.z } };
    if (m_ride->isRiding())
    {
        player.radius = m_ride->vehicle().build().radius;
        player.height = m_ride->vehicle().build().height;
    }
    const bool walks = m_ride->isRiding() && !m_ride->vehicle().build().shovesOrbs;
    if ((m_played->playsCharacter() && !walks) || m_select)
    {
        constexpr double FAR_BELOW = 10000.0; // Metres
        player.feet.y -= FAR_BELOW;
        player.walking = glm::vec2(0.0f);
    }
    return player;
}

float Scene_IC_Camp::playerEyeHeight() const
{
    if (m_ride->isRiding()) return m_ride->vehicle().build().height; // Of the driver
    if (m_played->playsCharacter()) return Orbs::CHARACTER_HEIGHT * 0.5f;
    return m_onFoot->eyeHeight();
}

bool Scene_IC_Camp::isCameraUnderwater()
{
    const sf::Vector3f& eye = m_entityManager.getTransform(m_camera).pos;
    return eye.y < m_land->highestWaterAt(eye.x, eye.z) && eye.y < seaAt(eye.x, eye.z).height;
}

// =========================================================================
// Astronomy & Time Systems
// =========================================================================

void Scene_IC_Camp::updateAstronomySystem()
{
    // The scene remains the master of its data variables, 
    // but the Astro domain handles the heavy lifting instantly.
    m_astroState = Astro::calculateState(
        m_gameYear, 
        m_gameMonth, 
        m_gameDayOfMonth, 
        m_gameTimeOfDay, 
        m_latitude, 
        m_longitude
    );

    if (static_cast<int>(m_gameTimeOfDay * 60.0) != m_shadowSunMinute) updateShadowSun();
}

void Scene_IC_Camp::updateWeather(float dt)
{
    Weather::Now now{ { m_windDirection.x, m_windDirection.y }, m_windSpeed, m_cloudCover };
    m_weather.update(dt, now);
    m_windDirection = { now.windDirection.x, now.windDirection.y };
    m_windSpeed     = now.windSpeed;
    m_cloudCover    = now.cloudCover;
}

void Scene_IC_Camp::updateShadowSun()
{
    m_shadowSunDirection = glm::normalize(toGLMVec3(m_astroState.sunDirection));
    m_shadowSunMinute    = static_cast<int>(m_gameTimeOfDay * 60.0);
}

// =========================================================================
// Level & Entity Spawning
// =========================================================================

void Scene_IC_Camp::loadLevel(const std::string& filename)
{
    m_entityManager = EntityManager();

    std::ifstream file(filename);
    std::string str;
    std::vector<BridgeLine> bridges;
    std::vector<RibbonLine> ribbons;
    std::vector<Vehicles::VehiclePlacement> vehicles;
    std::string orbMovementPath;
    int characterKind = 0;
    
    while (file >> str)
    {
        if (str == "Terrain")
        {
            std::string manifestPathStr;
            file >> manifestPathStr;
            
            m_terrainStreamer = std::make_unique<TerrainStreamer>(manifestPathStr);
            
            const auto& manifest = m_terrainStreamer->getManifest();
            
            m_latitude  = manifest.worldOriginLatLon.x;
            m_longitude = manifest.worldOriginLatLon.y;
            ribbons = loadRibbons(manifestPathStr);
        }
        else if (str == "Props")
        {
            file >> m_propsPath;
        }
        else if (str == "Plants")
        {
            std::string path;
            file >> path;
            m_plantKinds = loadPlantKinds(path);
        }
        else if (str == "PlantSeed")
        {
            std::uint32_t seed = 0;
            file >> seed;
            m_plantSeed = seed;
        }
        else if (str == "Fences")
        {
            file >> m_fencesPath;
        }
        else if (str == "Bridges")
        {
            std::string path;
            file >> path;
            bridges = loadBridges(path);
        }
        else if (str == "Walker" || str == "Buggy" || str == "Watercraft" || str == "Biplane")
        {
            Vehicles::VehiclePlacement placement;
            placement.kind = str;
            file >> placement.offset.x >> placement.offset.y >> placement.yaw;
            vehicles.push_back(placement);
        }
        else if (str == "OrbMovement")
        {
            file >> orbMovementPath;
        }
        else if (str == "Camera")
        {
            file >> m_cameraConfig.FOVY
                 >> m_cameraConfig.NEAR_PLANE
                 >> m_cameraConfig.FAR_PLANE;
        }
        else if (str == "Player")
        {
            file >> m_playerConfig.MOVE_SPEED
                 >> m_playerConfig.ROTATION_SPEED
                 >> m_playerConfig.HEIGHT_OFFSET
                 >> m_playerConfig.EYE_OFFSET
                 >> m_playerConfig.POSITION_X
                 >> m_playerConfig.POSITION_Z;
        }
        else if (str == "Facing")
        {
            file >> m_startFacing;
        }
        else if (str == "Character")
        {
            std::string name;
            file >> name;
            if (name == "choose")
            {
                m_select = std::make_unique<CharacterSelect>();
                continue;
            }
            const Assets& assets = Assets::Instance();
            const int     count  = assets.getOrbFancyUBO().count();
            int kind = 0;
            while (kind < count && assets.getOrbFancyName(kind) != name) ++kind;
            m_startsAsCharacter = kind < count;
            if (m_startsAsCharacter) characterKind = kind;
            else std::cerr << filename << ": there is no character called " << name << std::endl;
        }
        else if (str == "Fancies")
        {
            file >> m_wanderingFancies;
        }
        else if (str == "Animals")
        {
            std::string kind;
            int count = 0;
            file >> kind >> count;
            m_animalsAround.emplace_back(kind, count);
        }
        else if (str == "Critters")
        {
            file >> m_critterSettings;
        }
        else if (str == "CloudCover")
        {
            file >> m_cloudCover;
        }
        else if (str == "Weather")
        {
            std::string changes;
            file >> changes;
            m_weather.changesByItself = changes != "fixed";
        }
        else if (str == "DateTimePlace")
        {
            // Now only reading time parameters!
            file >> m_gameYear
                 >> m_gameMonth
                 >> m_gameDayOfMonth
                 >> m_gameTimeOfDay;
        }
    }
    
    m_land = std::make_unique<Land>(getTerrainContext(), *m_terrainStreamer, m_collision, *m_waterSurface, m_seaLevel);
    m_placedProps = std::make_unique<PlacedProps>(*m_land, m_collision, std::move(bridges));
    m_minimap->setRoads(ribbons);
    m_ribbons = std::make_unique<Ribbons>(*m_land, m_collision, std::move(ribbons));
    m_orbs = std::make_unique<Orbs>(m_entityManager, *m_land, m_collision, m_player, orbMovementPath,
                                    [this](SoAEntityHandle e) { return isDirected(e); });
    m_animals = std::make_unique<Animals>(*m_land, m_collision);
    m_figures = std::make_unique<Figures>(m_entityManager, *m_land, *m_orbs);
    if (!m_critterSettings.empty()) m_studio = std::make_unique<CritterStudio>(*m_animals, m_critterSettings);
    m_played = std::make_unique<PlayedCharacter>(m_entityManager, *m_land, m_collision, *m_orbs, m_player, m_camera, characterKind);
    m_onFoot = std::make_unique<OnFoot>(m_entityManager, *m_land, m_collision, *m_splashes, *m_seaSounds, m_player, m_camera, m_playerConfig);
    m_gates = std::make_unique<Gates>(*m_placedProps, m_collision, m_orbs->physics());
    m_vehicles = std::make_unique<Vehicles>(
        Vehicles::Surroundings{ .entities = m_entityManager, .player = m_player, .camera = m_camera, .land = *m_land, .collision = m_collision,
                                .orbPhysics = m_orbs->physics(), .splashes = *m_splashes, .seaSounds = *m_seaSounds },
        std::move(vehicles), [this] { return m_ride->driver(); });
    m_ride = std::make_unique<Ride>(m_entityManager, *m_land, m_collision, *m_orbs, *m_vehicles, *m_played, m_player, m_camera);

    std::srand(std::time(0));
    m_homeLocationXZ = WCH::hexToWorld(m_playerConfig.POSITION_X, m_playerConfig.POSITION_Z);
    for (const auto& [kind, count] : m_animalsAround) m_animals->scatter(kind, count, { m_homeLocationXZ.x, m_homeLocationXZ.y });
    m_homeLocation3D = sf::Vector3f(m_homeLocationXZ.x, heightAt(m_homeLocationXZ.x, m_homeLocationXZ.y), m_homeLocationXZ.y);
    m_terrainStreamer->update({m_homeLocation3D.x, m_homeLocation3D.z});
}

void Scene_IC_Camp::spawnPlayer()
{
    m_player = m_entityManager.addEntity("player");
    m_playerConfig.ROTATION_SPEED = Astro::toRad(m_playerConfig.ROTATION_SPEED);
    sf::Vector2f playerPosition = WCH::hexToWorld(m_playerConfig.POSITION_X, m_playerConfig.POSITION_Z);
    sf::Vector3f spawnPos(playerPosition.x, heightAt(playerPosition.x, playerPosition.y), playerPosition.y);
    CTransform3D playerTransform(spawnPos);
    playerTransform.setOrientation(Heading::facing({ std::sin(glm::radians(m_startFacing)), -std::cos(glm::radians(m_startFacing)) }));
    m_entityManager.addPlayer(m_player, CPlayer());
    m_entityManager.addTransform(m_player, playerTransform);
    m_entityManager.addInput(m_player, CInput());
    m_entityManager.addPhysics(m_player, CPhysics());
    m_entityManager.addGaitCycle(m_player, CGaitCycle()); // phase, previous phase, step rate, vertical amplitude, lateral amplitude
    auto& phys = m_entityManager.getPhysics(m_player);
    phys.onGround = true;
}

void Scene_IC_Camp::spawnCamera()
{
    m_camera = m_entityManager.addEntity("camera");
    m_cameraConfig.FOVY = Astro::toRad(m_cameraConfig.FOVY);
    CTransform3D cameraTransform;
    cameraTransform.setRotation(0.0f, 0.0f, 0.0f);
    m_entityManager.addCamera(m_camera, CCamera(
        m_cameraConfig.FOVY,
        float(m_cameraConfig.VIEWPORT_WIDTH)/m_cameraConfig.VIEWPORT_HEIGHT,
        m_cameraConfig.NEAR_PLANE,
        m_cameraConfig.FAR_PLANE,
        sf::Vector2u(m_cameraConfig.VIEWPORT_WIDTH, m_cameraConfig.VIEWPORT_HEIGHT)
        ));
    m_entityManager.addTransform(m_camera, cameraTransform);
}

// =========================================================================
// Rendering Systems & Pipeline
// =========================================================================

void Scene_IC_Camp::renderGlass()
{
    // The sky map is still bound for the sea
    constexpr int SKY_MAP_UNIT = 2; // As in OceanPass
    Uniforms::useProgram(m_glassProgram);
    glUniform1i(Uniforms::Ocean::SkyMap, SKY_MAP_UNIT);
    lookUnderwater(isCameraUnderwater());
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    m_vehicles->drawGlass();
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

bool Scene_IC_Camp::useGate()
{
    const bool  isLong  = m_ride->isRiding() && !m_ride->vehicle().build().turnsToLook;
    const float reach   = 3.0f + (isLong ? m_ride->vehicle().build().reach.y : 0.0f); // Metres from its middle

    const auto& player = m_entityManager.getTransform(m_player);
    const sf::Vector3f forward = forwardFromTransform(player);
    const glm::vec2 ahead = m_played->playsCharacter() ? m_played->m_characterControl.heading() : glm::normalize(glm::vec2(forward.x, forward.z));
    return m_gates->useGate(toGLMVec3(player.pos), ahead, reach);
}

void Scene_IC_Camp::placeWaitingProps()
{
    m_gates->hang(m_placedProps->placeWaitingProps());
}

void Scene_IC_Camp::updateGates(float dt)
{
    const auto& player = m_entityManager.getTransform(m_player);
    const auto& stance = m_entityManager.getPhysics(m_player);
    const bool rides = m_ride->isRiding();
    const CollisionWorld::Body body{
        .radius = rides ? m_ride->vehicle().build().radius : stance.colliderRadius,
        .feet   = player.pos.y,
        .head   = player.pos.y + (rides ? m_ride->vehicle().build().height : stance.isCrouching ? stance.crouchHeight : stance.standingHeight) };

    std::optional<Gates::Passer> passer;
    if (!m_played->playsCharacter() || rides) passer = { { player.pos.x, player.pos.z }, body }; // Otherwise it counts as an orb
    m_gates->updateGates(dt, passer);
}

void Scene_IC_Camp::updateWildPlants()
{
    if (!m_plantSeed) return;
    if (!m_wildPlants)
    {
        m_wildPlants = std::make_unique<WildPlants>(m_plantKinds, *m_plantSeed,
                                                    [](const std::string& name) { return Assets::Instance().getModel(name); });
        m_propsKeptClear = std::numeric_limits<std::size_t>::max();
    }

    // Leave room for everything that was put somewhere on purpose
    std::size_t placed = 0;
    for (const PlacedProps::PropGroup& group : m_placedProps->groups()) placed += group.placed.size();
    if (placed != m_propsKeptClear)
    {
        m_propsKeptClear = placed;
        constexpr float HOME_CLEARING = 40.0f, TREE_ROOM = 2.5f, UNDER_TREES = 0.8f; // Metres
        std::vector<KeepClear> places{ { { m_homeLocationXZ.x, m_homeLocationXZ.y }, HOME_CLEARING, 0.0f } };
        for (const PlacedProps::PropGroup& group : m_placedProps->groups())
        {
            const bool isPlant = std::ranges::any_of(m_plantKinds, [&](const auto& kind) { return Assets::Instance().getModel(kind.first) == group.model; });
            for (const ModelInstance& prop : group.placed)
            {
                const float radius = group.model->radius() * prop.positionAndScale.w * std::max(prop.stretchAndRise.x, 1.0f);
                places.push_back({ { prop.positionAndScale.x, prop.positionAndScale.z }, radius + TREE_ROOM,
                                   isPlant ? std::min(radius, UNDER_TREES) : radius });
            }
        }
        m_wildPlants->keepClear(std::move(places), m_collision);
    }

    // Beyond the edge of the map there is nothing to wait for
    using namespace WorldCoordinates::Square;
    const TerrainManifest& manifest = m_terrainStreamer->getManifest();
    const TileCoord        origin   = m_terrainStreamer->getOriginTile();
    const auto isLoaded = [&](float x, float z)
    {
        const TileCoord tile = worldPosToAbsoluteTile({ x, z }, origin);
        return tile.row < manifest.tileBoundsUpperLeft.row || tile.row > manifest.tileBoundsLowerRight.row
            || tile.col < manifest.tileBoundsUpperLeft.col || tile.col > manifest.tileBoundsLowerRight.col
            || m_land->isLoaded(x, z);
    };
    const sf::Vector3f camera = m_entityManager.getTransform(m_camera).pos, player = m_entityManager.getTransform(m_player).pos;
    m_wildPlants->update({ camera.x, camera.z }, { player.x, player.z },
                         { [this](float x, float z) { return heightAt(x, z); }, m_seaLevel,
                           [this](float x, float z) { return std::min(m_land->toRoad(x, z), m_land->toRibbon(x, z)); },
                           [this](float x, float z) { return m_land->stillWaterAt(x, z); },
                           [this](float x, float z) -> const CoverKind& { return coverKind(m_coverKinds, m_land->coverAt(x, z)); } }, isLoaded, m_collision);
}

void Scene_IC_Camp::updateCamera(float dt) 
{
    // The curtain opens slowly, and closes when the choice is made
    const bool closes = m_select && (!m_select->hasBegun() || m_select->closesCurtain());
    constexpr float OPENING = 1.6f, CLOSING = 3.0f; // Per second
    m_curtain = std::clamp(m_curtain + (closes ? CLOSING : -OPENING) * std::min(dt, 0.05f), 0.0f, 1.0f);

    if (m_select)
    {
        if (!m_select->hasBegun()) return;
        auto& view   = m_entityManager.getCamera(m_camera);
        auto& camera = m_entityManager.getTransform(m_camera);
        glm::vec3 position = m_select->cameraPosition(view.aspectRatio);
        position.y = std::max(position.y, heightAt(position.x, position.z) + 0.5f);
        camera.pos = { position.x, position.y, position.z };
        camera.setOrientation(m_select->cameraOrientation(position));
        view.nearPlane = 0.3f;
        view.fovY      = m_cameraConfig.FOVY;
        return;
    }
    const Camera::Lens lens{ .nearPlane = m_cameraConfig.NEAR_PLANE, .fovY = m_cameraConfig.FOVY };
    if (m_played->playsCharacter())
    {
        m_ride->updateFollowCamera(dt, lens);
        m_ride->updateCockpitCamera(dt);
        return;
    }

    m_onFoot->updateCamera(dt, lens);
}

void Scene_IC_Camp::updateHUDData()
{
    const CTransform3D& player = m_entityManager.getTransform(m_player);
    const sf::Vector3f  forward = forwardFromTransform(player);
    const glm::vec2     flat(forward.x, forward.z);
    if (glm::length(flat) > 1.0e-3f) m_mapAhead = glm::normalize(flat); // Straight up or down it stays

    constexpr float AUTOMATIC = 0.42f; // How bright the frame is then
    const float lamp = m_headlightState == HeadlightState::On ? 1.0f : m_headlightState == HeadlightState::Auto ? AUTOMATIC : 0.0f;
    m_minimap->render({ .place = { player.pos.x, player.pos.z }, .ahead = m_mapAhead, .home = { m_homeLocationXZ.x, m_homeLocationXZ.y },
                        .seaLevel = m_seaLevel, .lamp = lamp, .isDark = isDark(), .isLarge = m_isMapLarge },
                      m_lastFrameTime, m_game.window().getSize(), *m_terrainStreamer, m_game.renderer2D(), m_fullscreenVAO);

    m_hudData.mousePos = m_cachedMousePos;
    m_hudData.leftMousePressed = m_leftMousePressed;
    m_hudData.heading = glm::degrees(std::atan2(m_mapAhead.x, -m_mapAhead.y));
    m_hudData.map = m_minimap.get();
}

void Scene_IC_Camp::buildHud()
{
    m_hud = std::make_unique<HUD>(m_game.window().getSize());
}

glm::vec4 Scene_IC_Camp::underwaterEye(bool isUnderwater) const
{
    const sf::Vector3f& eye = m_entityManager.getTransform(m_camera).pos;
    return { isUnderwater ? 1.0f : 0.0f, m_land->stillWaterAt(eye.x, eye.z), m_lastFrameTime,
             shouldHeadlightsBeOn() ? HEADLAMP_INTENSITY : 0.0f };
}

void Scene_IC_Camp::lookUnderwater(bool isUnderwater) const
{
    const glm::vec4 eye = underwaterEye(isUnderwater);
    glUniform4fv(Uniforms::Underwater::Eye, 1, &eye[0]);
}

Lamp Scene_IC_Camp::headlamp() const
{
    // Characters to choose from are lit softly, also under a cloud
    constexpr float FILL_LIGHT = 1.2f;

    const auto& eye = m_entityManager.getTransform(m_camera);
    glm::vec3 lamp = toGLMVec3(eye.pos);
    glm::vec3 beam = eye.orientation() * glm::vec3(0.0f, 0.0f, -1.0f);
    if (m_played->playsCharacter())
    {
        lamp = m_played->lampPlace();
        beam = m_played->lampBeam();
        if (m_ride->isSeated())
        {
            // In front of the lamps on the nose of the vehicle
            const Vehicle& vehicle = m_ride->vehicle();
            lamp = vehicle.onBody(vehicle.build().lamp);
        }
    }
    if (m_select)
    {
        // Beside the camera, so their faces do not look flat
        const glm::vec3 aside = eye.orientation() * glm::vec3(-1.8f, 1.3f, 0.0f);
        lamp += aside;
        beam  = glm::normalize(beam * CharacterSelect::DISTANCE - aside);
    }
    constexpr float GLOW = 0.5f;
    return { .intensity = m_select ? FILL_LIGHT : HEADLAMP_INTENSITY,
             .range     = 200.0f,
             .isOn      = m_select || shouldHeadlightsBeOn(),
             .position  = lamp,
             .glow      = m_played->playsCharacter() ? GLOW : 0.0f,
             .beam      = beam,
             .eyeShine  = m_select ? 0.0f : 1.0f };
}

OceanPass::Cabins Scene_IC_Camp::nearestCabins() const
{
    std::vector<const Vehicle*> boats;
    for (const Vehicles::ParkedVehicle& parked : m_vehicles->all())
        if (parked.vehicle->build().floats) boats.push_back(parked.vehicle.get());
    const glm::vec3 eye = toGLMVec3(m_entityManager.getTransform(m_camera).pos);
    std::ranges::sort(boats, {}, [&](const Vehicle* boat) { return glm::distance(boat->position(), eye); });
    OceanPass::Cabins cabins{};
    for (std::size_t i = 0; i < std::min(boats.size(), OceanPass::CABINS); ++i)
    {
        const Vehicle::Joint body = boats[i]->body();
        cabins[i * 2]     = glm::vec4(body.position, 1.0f);
        cabins[i * 2 + 1] = { body.rotation.x, body.rotation.y, body.rotation.z, body.rotation.w };
    }
    return cabins;
}

bool Scene_IC_Camp::shouldHeadlightsBeOn() const
{
    switch (m_headlightState)
    {
    case HeadlightState::Off:
        return false;
    case HeadlightState::On:
        return true;
    case HeadlightState::Auto:
    default:
        return isDark();
    }
}

bool Scene_IC_Camp::isDark() const
{
    return m_astroState.sunDirection.y < 0.12f || m_sunIntensity < 0.5f || m_astroState.eclipse.daylight < 0.3f;
}

void Scene_IC_Camp::drawShadowCasters(int cascade)
{
    const glm::mat4& lightViewProj = m_shadowMaps->lightViewProj(cascade);
    const glm::vec3 cameraPos = toGLMVec3(m_entityManager.getTransform(m_camera).pos);

    m_orbPass->drawShadows(cascade, lightViewProj);

    // --- PROP SHADOWS ---
    Uniforms::useProgram(m_meshShadowProgram);
    glUniformMatrix4fv(Uniforms::ShadowPass::LightViewProj,
                    1, GL_FALSE, &lightViewProj[0][0]);
    m_placedProps->draw();
    constexpr float BRIDGE_SHADOW = 60.0f; // Metres
    m_ribbons->draw(lightViewProj, cameraPos, ShadowMaps::CASCADE_ENDS[cascade] + BRIDGE_SHADOW);
    if (m_wildPlants)
    {
        // A low sun throws the shadows of trees far. Those of grass are lost beyond the finest cascades
        constexpr float SHADOW_LENGTH = 110.0f;
        const float end = ShadowMaps::CASCADE_ENDS[cascade];
        m_wildPlants->draw({ lightViewProj, cameraPos, end + SHADOW_LENGTH, cascade < 2 ? end + 5.0f : 0.0f });
    }
    m_vehicles->draw();
    constexpr float ANIMAL_SHADOW = 20.0f; // Metres. A low sun may cut them short
    m_figures->drawShadows(ShadowMaps::CASCADE_ENDS[cascade] + ANIMAL_SHADOW);
    m_animals->draw(std::min(ShadowMaps::CASCADE_ENDS[cascade] + ANIMAL_SHADOW, Animals::SEEN));
}

void Scene_IC_Camp::initUBOs() 
{
    // 1. Generate the buffer object
    glGenBuffers(1, &m_cameraUBO);
    
    // 2. Bind it as a Uniform Buffer
    glBindBuffer(GL_UNIFORM_BUFFER, m_cameraUBO);
    
    // 3. Allocate memory space for the struct (null pointer means allocate space but don't copy yet)
    glBufferData(GL_UNIFORM_BUFFER, sizeof(CameraBlock), nullptr, GL_DYNAMIC_DRAW);
    
    // 4. Unbind to keep state clean
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    // 5. Explicitly link this buffer handle to global Uniform Binding Slot 0
    glBindBufferBase(GL_UNIFORM_BUFFER, CameraBlock::kBindingPoint, m_cameraUBO);

    glGenBuffers(1, &m_envUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_envUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(EnvironmentBlock), nullptr, GL_DYNAMIC_DRAW);
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    // Link to Slot 1
    glBindBufferBase(GL_UNIFORM_BUFFER, EnvironmentBlock::kBindingPoint, m_envUBO);

    glGenBuffers(1, &m_atmoUBO);
    glBindBuffer(GL_UNIFORM_BUFFER, m_atmoUBO);
    glBufferData(GL_UNIFORM_BUFFER, sizeof(AtmosphereBlock), nullptr, GL_STATIC_DRAW); // Or GL_DYNAMIC_DRAW if you update dynamically
    glBindBuffer(GL_UNIFORM_BUFFER, 0);

    glBindBufferBase(GL_UNIFORM_BUFFER, AtmosphereBlock::kBindingPoint, m_atmoUBO);
}

void Scene_IC_Camp::renderProps()
{
    Uniforms::useProgram(m_meshProgram);
    glDisable(GL_CULL_FACE); // mesh.frag lights both sides
    m_placedProps->draw();
    const CTransform3D& camera = m_entityManager.getTransform(m_camera);
    const glm::mat4 view = glm::make_mat4(Camera::getViewMatrix(camera).data());
    const glm::mat4 proj = glm::make_mat4(Camera::getProjectionMatrix(m_entityManager.getCamera(m_camera)).data());
    const glm::mat4 viewProj = proj * glm::mat4(glm::mat3(view)); // From positions relative to the camera
    m_ribbons->draw(viewProj, toGLMVec3(camera.pos));
    if (m_wildPlants) m_wildPlants->draw({ viewProj, toGLMVec3(camera.pos) });
    m_vehicles->draw();
    m_animals->draw();
    m_figures->draw();

    if (m_overlay->m_drawCollision)
    {
        // Wireframes over everything drawn so far
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glDepthFunc(GL_ALWAYS);
        m_placedProps->drawColliders();
        glDepthFunc(GL_LEQUAL);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    }
    m_animals->drawEyes();
    m_figures->drawEyes();
    Uniforms::useProgram(0);
}

void Scene_IC_Camp::blitToScreen(GLuint tex)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    sf::Vector2u windowSize = m_game.window().getSize();
    glViewport(0, 0, windowSize.x, windowSize.y);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    Uniforms::useProgram(m_blitProgram);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, tex);
    glUniform1i(Uniforms::Blit::InputTex, 0);

    if (m_blitVAO == 0) {
        static const float quadVerts[] = {
            -1.f, -1.f,
             1.f, -1.f,
             1.f,  1.f,
            -1.f, -1.f,
             1.f,  1.f,
            -1.f,  1.f,
        };
        glGenVertexArrays(1, &m_blitVAO);
        glGenBuffers(1, &m_blitVBO);
        glBindVertexArray(m_blitVAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_blitVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(0);
        glBindVertexArray(0);
    }

    glBindVertexArray(m_blitVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // ==================== CLEANUP ====================
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    Uniforms::useProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

// =========================================================================
// Orb Updates
// =========================================================================

void Scene_IC_Camp::updateSplashes(float dt)
{
    const auto& eye = m_entityManager.getTransform(m_camera).pos;
    const auto  isNear = [&](const glm::dvec3& place)
    {
        return glm::distance(glm::dvec2(place.x, place.z), glm::dvec2(eye.x, eye.z)) < Splashes::REACH;
    };

    m_splashes->update(dt);

    const auto& player = m_entityManager.getTransform(m_player);
    if (m_entityManager.getPhysics(m_player).waterDepth > 0.1f)
    {
        constexpr float SPACING = 0.8f, WIDTH = 0.35f; // Metres
        const OrbPhysics::Water::Surface sea = seaAt(player.pos.x, player.pos.z);
        const float speed = glm::length(toGLMVec3(player.velocity) - sea.velocity);
        m_playerStirred += speed * dt;
        const bool isDeep = sea.height - (player.pos.y + playerEyeHeight()) > 0.4f;
        if (m_playerStirred > SPACING && !isDeep)
        {
            m_playerStirred = 0.0f;
            m_splashes->stir({ player.pos.x, sea.height, player.pos.z }, WIDTH, speed);
        }
    }

    for (const OrbPhysics::Splash& splash : m_orbs->physics().splashes())
    {
        if (!isNear(splash.place)) continue;
        m_splashes->splash(splash.place, splash.radius, splash.speed);
        m_seaSounds->splash(splash.place, splash.radius, splash.speed);
    }

    for (OrbBody& body : m_orbs->physics().bodies())
    {
        // One ring for every bit of the way
        if (body.stirred < 0.2f + 0.9f * body.groundRadius) continue;
        body.stirred = 0.0f;
        if (!body.asleep && body.submerged > 0.0f && isNear(body.position))
            m_splashes->stir(body.position, body.groundRadius, body.stirring);
    }
}

void Scene_IC_Camp::updateSeaSounds(float dt)
{
    const auto&        camera  = m_entityManager.getTransform(m_camera);
    const sf::Vector3f forward = Camera::getForward(camera);
    const glm::vec2    flat(forward.x, forward.z);

    SeaSounds::Listener listener;
    listener.ears     = { camera.pos.x, camera.pos.y, camera.pos.z };
    listener.aboveSea = std::max(camera.pos.y - m_seaLevel, 0.0f);
    listener.isUnder  = isCameraUnderwater();
    if (glm::length(flat) > 0.001f) listener.facing = glm::normalize(flat);
    m_seaSounds->update(dt, listener, *m_waterSurface, [this](const glm::vec2& xz) { return m_seaLevel - heightAt(xz.x, xz.y); }, m_windSpeed);
}

float Scene_IC_Camp::daylight() const
{
    // The same twilight as dayLightingFactor() in celestial.glsl
    const float sunHeight = glm::degrees(std::asin(glm::clamp(m_astroState.sunDirection.y, -1.0f, 1.0f)));
    return glm::smoothstep(-8.0f, 12.0f, sunHeight);
}

void Scene_IC_Camp::updateAnimals(float dt)
{
    m_animals->update(dt, { .feet = toGLMVec3(m_entityManager.getTransform(m_player).pos), .face = playerFace(),
                            .camera = toGLMVec3(m_entityManager.getTransform(m_camera).pos), .daylight = daylight() });
}

void Scene_IC_Camp::updateFigures(float dt)
{
    std::vector<Figures::Member> members;
    if (m_select)
        for (const auto& candidate : m_select->candidates()) members.push_back({ candidate.entity, &candidate.control, std::nullopt });
    else if (m_played->playsCharacter()) members.push_back({ m_played->character(), &m_played->m_characterControl, m_ride->seat() });

    const auto inside = m_ride->hiddenDriver() ? std::optional(m_played->character()) : std::nullopt;
    m_figures->update(dt, members, toGLMVec3(m_entityManager.getTransform(m_camera).pos), inside);
    if (const Figure* played = m_played->playsCharacter() ? m_figures->of(m_played->character()) : nullptr) m_played->hearSteps(played->steps());
}

bool Scene_IC_Camp::isTyping() const { return m_studio && m_studio->isOpen(); }

void Scene_IC_Camp::updateStudio()
{
    if (!m_studio) return;
    const bool wasOpen = m_studio->isOpen();
    const CTransform3D& player = m_entityManager.getTransform(m_player);
    m_studio->update({ { player.pos.x, player.pos.z }, m_mapAhead, m_land->isLoaded(player.pos.x, player.pos.z) });
    const sf::Vector2u size = m_game.window().getSize();
    m_studio->draw({ size.x, size.y }, m_game.readingFont());
    if (!wasOpen || m_studio->isOpen()) return;
    m_cursorMode = false;
    m_game.setMouseCaptured(true);
}

void Scene_IC_Camp::updateOrbEyes(float dt)
{
    const float daylight = this->daylight();

    constexpr float WALKING_SPEED = 0.5f;
    const sf::Vector3f& velocity = m_entityManager.getTransform(m_player).velocity;

    Orbs::EyesView view{
        .playerFace  = playerFace(),
        .playerWalks = std::hypot(velocity.x, velocity.z) > WALKING_SPEED,
        .daylight    = daylight,
        .character   = std::nullopt,
        .face        = [&](SoAEntityHandle character) { return m_figures->face(character); },
        .direct      = [&](const OrbBody& body, CEyes& eyes)
        {
            if (m_select)
            {
                const auto& candidates = m_select->candidates();
                const auto  self  = std::ranges::find_if(candidates, [&](const auto& candidate) { return candidate.entity == body.owner; });
                const int   index = static_cast<int>(self - candidates.begin());
                EyeBehaviour::lookAt(eyes, m_select->lookTarget(index, [&](int other)
                {
                    return toGLMVec3(m_entityManager.getTransform(candidates[other].entity).pos);
                }));
                const bool isPicked = m_select->isConfirmed() && index == m_select->chosen();
                EyeBehaviour::setMood(eyes, isPicked ? EyeMood::Happy : EyeMood::Calm);
            }
            else
            {
                const auto& t = m_entityManager.getTransform(body.owner);
                // Eyes on the way ahead, and wide open when it falls a long way
                constexpr float FALLING = 9.0f, DIZZY = 4.0f; // Metres and radians per second
                const glm::vec2 ahead = m_played->m_characterControl.heading() * 10.0f;
                if (glm::length(body.spin) < DIZZY)
                    EyeBehaviour::lookAt(eyes, toGLMVec3(t.pos) + glm::vec3(ahead.x, 0.5f, ahead.y));
                else EyeBehaviour::lookAhead(eyes);
                EyeBehaviour::setMood(eyes, body.velocity.y < -FALLING ? EyeMood::Scared : EyeMood::Calm);
            }
        } };
    if (m_played->playsCharacter())
    {
        const sf::Vector3f& at = m_entityManager.getTransform(m_played->character()).pos;
        view.character = glm::dvec3(at.x, at.y, at.z);
    }
    m_orbs->updateOrbEyes(dt, view);

    if (m_ride->isRiding())
    {
        // The driver has no body among the orbs
        const auto& t    = m_entityManager.getTransform(m_played->character());
        const auto& orb  = m_entityManager.getOrb(m_played->character());
        auto&       eyes = m_entityManager.getEyes(m_played->character());
        const glm::vec4& eye    = Assets::Instance().getOrbFancyShape(orb.speciesIdx).eyeCentreAndSpecies;
        const glm::vec3  centre = toGLMVec3(t.pos);
        const glm::quat  orientation = t.orientation();
        EyeBehaviour::lookAt(eyes, centre + glm::vec3(m_ride->lookingTo().x, std::tan(m_ride->lookingUp()), m_ride->lookingTo().y) * 10.0f);
        EyeBehaviour::setMood(eyes, m_ride->vehicle().isInAir() ? EyeMood::Happy : EyeMood::Calm);
        const Figure::Joint face = m_figures->face(m_played->character()).value_or(Figure::Joint{ centre + orientation * glm::vec3(0.0f, eye.z, -eye.x) * orb.radius, orientation });
        m_orbs->m_eyeBehaviour.update(eyes, face.position, face.rotation, daylight, dt);
    }
}

glm::vec3 Scene_IC_Camp::playerFace()
{
    const float height = playerEyeHeight();
    return toGLMVec3(m_entityManager.getTransform(m_player).pos) + glm::vec3(0.0f, height, 0.0f);
}

// =========================================================================
// Coordinate and Color Utilities
// =========================================================================

sf::Vector3f Scene_IC_Camp::screenToWorld(sf::Vector2i position) const 
{
    if (!m_cursorMode) {
        return { 0.f, 0.f, 0.f };
    }

    auto& cam = m_entityManager.getTransform(m_camera);
    auto& camConfig = m_cameraConfig;

    if (position.x < 0 || position.y < 0 ||
        position.x >= (int)camConfig.VIEWPORT_WIDTH || position.y >= (int)camConfig.VIEWPORT_HEIGHT) {
        return { 0.f, 0.f, 0.f };
    }

    float aspectRatio = float(camConfig.VIEWPORT_WIDTH) / camConfig.VIEWPORT_HEIGHT;

    // Reconstruct ray in camera space
    float x_ndc = (position.x / float(camConfig.VIEWPORT_WIDTH)) * 2.0f - 1.0f;
    float y_ndc = 1.0f - (position.y / float(camConfig.VIEWPORT_HEIGHT)) * 2.0f;
    float f = std::tan(camConfig.FOVY * 0.5f);

    sf::Vector3f rayDir = Camera::cameraToWorld(sf::Vector3f(x_ndc * f * aspectRatio, y_ndc * f, -1.0f), cam);
    rayDir = Camera::normalize(rayDir);

    float rayShallowness = std::abs(rayDir.y);
    if (rayShallowness < 0.000001f) {
        rayDir.y = rayDir.y < 0.0f ? -0.000001f : 0.000001f;
        rayShallowness = 0.000001f;
    }

    float t = 0.0f;
    float tPrev = 0.0f;
    bool isHit = false;

    for (int i = 0; i < 512; ++i) {
        if (t > camConfig.FAR_PLANE) {
            break;
        }

        sf::Vector3f p = cam.pos + rayDir * t;
        float h = heightAt(p.x, p.z);
        float distToSurf = p.y - h;

        if (distToSurf < 0.0f) {
            float t_low = tPrev;
            float t_high = t;
            for (int j = 0; j < 12; ++j) {
                float t_mid = 0.5f * (t_low + t_high);
                sf::Vector3f p_mid = cam.pos + rayDir * t_mid;
                if (p_mid.y < heightAt(p_mid.x, p_mid.z)) {
                    t_high = t_mid;
                } else {
                    t_low = t_mid;
                }
            }

            t = 0.5f * (t_low + t_high);
            isHit = true;
            break;
        }

        float angleScale = std::max(rayShallowness, 0.12f);
        float stepSize = std::max(10.0f, (distToSurf / angleScale) * 0.55f);
        stepSize = std::clamp(stepSize, 1.0f, 220.0f);
        tPrev = t;
        t += stepSize;
    }

    if (!isHit) {
        return { 0.f, 0.f, 0.f };
    }

    return {
        cam.pos.x + rayDir.x * t,
        cam.pos.y + rayDir.y * t,
        cam.pos.z + rayDir.z * t
    };
}

float Scene_IC_Camp::getCameraHeightAboveGround(const sf::Vector3f& camPos) const 
{
    float groundHeight = heightAt(camPos.x, camPos.z);
    return camPos.y - groundHeight;
}

void Scene_IC_Camp::drawFpsCounter()
{
    sf::Text text(Assets::Instance().getFont("Good"), std::format("FPS: {:.1f}", m_fps), 24);
    text.setPosition({18.f, 14.f});
    text.setFillColor(Theme::color("shadow-strong"));
    m_game.renderer2D().draw(text);

    text.move({-2.f, -2.f});
    text.setFillColor(sf::Color::White);
    m_game.renderer2D().draw(text);
}
