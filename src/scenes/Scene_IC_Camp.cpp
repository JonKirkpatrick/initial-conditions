#include <GL/glew.h>
#include "scenes/Scene_IC_Camp.h"
#include "environment/FencePlacements.h"
#include "environment/Heading.h"
#include "core/WorldCoordinates.hpp"
#include "core/GameEngine.h"
#include "core/Assets.h"
#include "renderer/OrbInstanceBuffer.h"
#include <SFML/Graphics.hpp>
#include <SFML/OpenGL.hpp>
#include <SFML/Graphics/CoordinateType.hpp>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <algorithm>
#include <cmath>
#include "thirdparty/imgui/imgui.h"
#include "renderer/Camera.h"
#include "environment/Astro.hpp"
#include "environment/TerrainStreamer.h"
#include "renderer/ShaderLocations.h"
#include <random>
#include <set>
#include <glm/gtc/constants.hpp>
#include <array>
#include <filesystem>
#include <format>
#include <fstream>
#include <omp.h>

// =========================================================================
// File-Local Static Helper Utilities
// =========================================================================

/// Whether to draw the terrain's depth first so that hidden pixels are never shaded.
/// Apple GPUs already skip hidden pixels in hardware, so there it only adds geometry work.
#ifdef __APPLE__
static constexpr bool terrainDepthPrePass = false;
#else
static constexpr bool terrainDepthPrePass = true;
#endif

static glm::vec3 toGLMVec3(const sf::Vector3f& v) 
{
    return glm::vec3(v.x, v.y, v.z);
}

static glm::vec4 toGLMVec4(const sf::Glsl::Vec4& v) 
{
    return glm::vec4(v.x, v.y, v.z, v.w);
}

static sf::Vector3f forwardFromTransform(const CTransform3D& transform)
{
    return Camera::cameraToWorld(sf::Vector3f(0.f, 0.f, -1.f), transform);
}

static float length(const sf::Vector3f& v)
{
    return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
}

static float dot(const sf::Vector3f& a, const sf::Vector3f& b)
{
    return a.x * b.x + a.y * b.y + a.z * b.z;
}

static sf::Vector3f cross(const sf::Vector3f& a, const sf::Vector3f& b)
{
    return sf::Vector3f(
        a.y * b.z - a.z * b.y,
        a.z * b.x - a.x * b.z,
        a.x * b.y - a.y * b.x
    );
}

// =========================================================================
// Namespace Aliases
// =========================================================================

namespace WCS = WorldCoordinates::Square;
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
    sGaitAndFootsteps(dt);
    
    sf::Vector3f playerPos = m_entityManager.getTransform(m_player).pos;
    m_terrainStreamer->update({playerPos.x, playerPos.z});
    placeWaitingProps();
    placeWaitingBridges();
    updateWildPlants();
    placeWaitingVehicles();
    
    m_entityManager.sUpdateTransformVectors();
    updateCamera(dt);
    updateSeaSounds(dt);
    updateHUDData();
    updateAstronomySystem();
    updateOrbShaderStorage();
    
    m_hud->update(m_game.window(), m_hudData);
    if (m_showGUI) {
        sGUI();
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
    if (m_select || !Bindings::reservedFor(input).empty()) return Scene::actionFor(input);
    const std::string_view action = m_game.bindings().actionOf(input);
    const bool isPad = std::holds_alternative<PadButton>(input);
    return isPad && action == InputAction::Brake ? std::string_view{} : action; // sPad() knows how far it is pulled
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
    if (m_riding == Riding::No && m_game.bindings().feel.leftTurns)
    {
        // Every direction by itself, so that going ahead does not make it turn faster.
        // Turning while going ahead does not slow it down either: a corner of the stick is all the way ahead
        const float most  = std::max(std::abs(pad.left.x), std::abs(pad.left.y));
        const float ahead = most > 0.0f ? -pad.left.y * pad.left.length() / most : 0.0f;
        input.stick = { pad.right.x, ahead };
        input.look  = { pad.left.x * std::abs(pad.left.x) * TURNING, pad.right.y * std::abs(pad.right.y) * TILTING };
    }
    const bool  flies = flownVehicle() != nullptr;
    const float gas   = m_game.bindings().pulled(InputAction::Sprint, pad, flies);
    input.pedals   = gas - m_game.bindings().pulled(InputAction::Brake, pad, flies);
    input.hurry    = gas > HURRYING;
    input.flying   = input.glancing = { 0.0f, 0.0f };
    if (!flies) return;

    // Gentle near the middle here as well
    const auto  eased = [](float way) { return way * (0.4f + 0.6f * way * way); };
    const float back  = m_game.bindings().feel.pullsUp ? pad.left.y : -pad.left.y;
    input.flying   = { eased(pad.left.x), eased(back) };
    input.glancing = pad.right;
    input.stick    = input.look = { 0.0f, 0.0f };
    const bool steers = m_game.bindings().pulled(InputAction::RudderLeft, pad, true) + m_game.bindings().pulled(InputAction::RudderRight, pad, true) > 0.0f;
    if (steers || input.pedals != 0.0f || input.flying != sf::Vector2f() || input.glancing != sf::Vector2f()) m_fliesByHand = true;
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
        else if (action.name() == InputAction::Interact) {
            // Holding the key down may repeat it. A driver opens gates from the seat
            if (!input.interact) m_riding == Riding::No ? useVehicle() || useGate() : useGate() || useVehicle();
            input.interact = true;
        }
        else if (action.name() == InputAction::SwitchView) {
            if (m_riding != Riding::No) m_fromCockpit = !m_fromCockpit;
            else if (m_playsCharacter) leaveCharacter();
            else                  becomeCharacter(m_characterKind);
        }
        else if (action.name() == InputAction::MouseWheelScroll) { m_followCamera.zoom(action.scrollDelta()); }
        else if (action.name() == InputAction::CameraCloser)  { m_followCamera.zoom(1.0f); }
        else if (action.name() == InputAction::CameraFurther) { m_followCamera.zoom(-1.0f); }
        else if (action.name() == InputAction::ShowGui)      { m_showGUI = !m_showGUI; }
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
    }
}

void Scene_IC_Camp::onEnter() 
{
    m_lastFrameTime = 0.0f; // It stood still meanwhile
    m_entityManager.getInput(m_player).mouseDelta = {0.f, 0.f};
    sf::Vector2u size = m_game.window().getSize();
    m_game.setMouseCaptured(!m_select); // It points at the characters while choosing one

    m_game.window().setActive(true); 
    
    m_cameraConfig.VIEWPORT_WIDTH  = size.x;
    m_cameraConfig.VIEWPORT_HEIGHT = size.y;
    
    m_gBufferWidth  = size.x;
    m_gBufferHeight = size.y;
    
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
    m_topdownMaxHeight = 1000.f;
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
    initializeGBuffer(m_cameraConfig.VIEWPORT_WIDTH, m_cameraConfig.VIEWPORT_HEIGHT);
    initializeSkyCubemap();
    m_seaPatches = std::make_unique<SeaPatches>();
    initializeShadowMap(m_shadowMapSize);
    initSSAONoiseTexture();
    initSSAOKernel();
    initSSAOFramebuffers();
    initUBOs();
    m_clouds = std::make_unique<Clouds>(m_cameraConfig.VIEWPORT_WIDTH, m_cameraConfig.VIEWPORT_HEIGHT);
    m_waterSurface = std::make_unique<WaterSurface>();
    m_splashes = std::make_unique<Splashes>();
    m_seaSounds = std::make_unique<SeaSounds>();
}

void Scene_IC_Camp::initLevelState() 
{
    initMoonTexture();
    initMinimapTarget();

    loadLevel(m_levelPath);
    buildOrbParts();
    loadOrbMovement();
    spawnPlayer();
    spawnCamera();
    spawnDebugOrbs(12000);
    spawnDebugFancy(m_wanderingFancies);
    loadProps();
    if (m_startsAsCharacter) becomeCharacter(m_characterKind);
    if (m_select) m_curtain = 1.0f; // Until the land has loaded
    m_entityManager.update();
    initializeOrbShaderStorage();

    m_terrainPatches = std::make_unique<TerrainPatches>();
    buildHud();
    
    updateHUDData();
    updateAstronomySystem();

    m_game.setMouseCaptured(!m_select);
    m_cursorMode = false;
}

void Scene_IC_Camp::cleanUpGraphicsResources() 
{
    destroyGBuffer();
    destroyShadowMap();
    m_ssaoPipeline.destroy();

    if (m_moonTexture != 0) {
        glDeleteTextures(1, &m_moonTexture);
        m_moonTexture = 0;
    }
    if (m_minimapFBO != 0) {
        glDeleteFramebuffers(1, &m_minimapFBO);
        m_minimapFBO = 0;
    }
    if (m_minimapTexture != 0) {
        glDeleteTextures(1, &m_minimapTexture);
        m_minimapTexture = 0;
    }

    // Assets owns the sky cubemap and shares it with later scenes, so it isn't deleted here
    m_skyCubemapHandle = 0;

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

    m_propGroups.clear();
    m_wildPlants.reset();
    m_terrainPatches.reset();
    m_clouds.reset();
    m_waterSurface.reset();
    m_splashes.reset();
    if (m_fullscreenVAO != 0) {
        glDeleteVertexArrays(1, &m_fullscreenVAO);
        m_fullscreenVAO = 0;
    }

    if (m_cubeVAO != 0) {
        glDeleteVertexArrays(1, &m_cubeVAO);
        m_cubeVAO = 0;
    }
    if (m_fancyVAO != 0) {
        glDeleteVertexArrays(1, &m_fancyVAO);
        m_fancyVAO = 0;
    }
    if (m_cubeVBO != 0) {
        glDeleteBuffers(1, &m_cubeVBO);
        m_cubeVBO = 0;
    }
    if (m_cubeEBO != 0) {
        glDeleteBuffers(1, &m_cubeEBO);
        m_cubeEBO = 0;
    }

    if (m_blitVAO != 0) {
        glDeleteVertexArrays(1, &m_blitVAO);
        m_blitVAO = 0;
    }
    if (m_blitVBO != 0) {
        glDeleteBuffers(1, &m_blitVBO);
        m_blitVBO = 0;
    }

    if (m_lightingVAO != 0) {
        glDeleteVertexArrays(1, &m_lightingVAO);
        m_lightingVAO = 0;
    }
    if (m_lightingVBO != 0) {
        glDeleteBuffers(1, &m_lightingVBO);
        m_lightingVBO = 0;
    }

    m_seaPatches.reset();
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

    glBindFramebuffer(GL_FRAMEBUFFER, m_gBufferFBO);
    glViewport(0, 0, m_gBufferWidth, m_gBufferHeight);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);

    // --- Terrain ---
    runTerrainPass();

    // --- Orb Creature ---
    renderOrbCreature();

    // --- Orb Fancy ---
    renderOrbFancy();

    // --- Props ---
    renderProps();

    // --- Shadow Pass ---
    runShadowPass();

    // --- SSAO Pass ---
    runSSAOPass();

    // --- SSAO Blur Pass ---
    runSSAOBlurPass();

    // --- Clouds ---
    m_clouds->render(m_gDepthTex, m_fullscreenVAO);

    // --- Sky for the Sea to Reflect ---
    renderSkyMap();
    const auto& eye = m_entityManager.getTransform(m_camera).pos;
    m_splashes->renderMap({ eye.x, eye.z });

    // --- Sky Pass ---
    renderSky();

    // --- Deferred Lighting Pass ---
    if (m_debugShowSSAOBlur)
    {
        blitToScreen(m_ssaoPipeline.blurTex);
    } else
    {
        deferredLighting();

        // --- Ocean Pass ---
        renderOceanGrid(); // Relies on the depth that the lighting leaves behind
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
}

// =========================================================================
// Movement & Physics
// =========================================================================

void Scene_IC_Camp::sMovement(float dt)
{
    // 1. Process Player Input specifically (Single-threaded)
    if (m_select)
    {
        updateSelect(dt);
    }
    else if (m_playsCharacter)
    {
        steerCharacter(dt);
    }
    else if (m_entityManager.hasTransform(m_player))
    {
        handlePlayerMovement(m_player, dt);
    }

    // 2. PARALLEL: Orbs. Those near the player are left to the physics; the rest bob in place
    m_collision.clearMovers();
    const sf::Vector3f playerPos = m_entityManager.getTransform(m_player).pos;
    const WCS::TileCoord originTile = m_terrainStreamer->getOriginTile();
    std::vector<SoAEntityHandle> nearby[2]; // Creatures, then fancies
    for (const bool fancy : { false, true })
    {
        // Further than the player can sprint in the longest frame plus the reach of the largest orb
        constexpr float NEARBY = 8.0f;
        std::vector<int> close, joining;

        const auto& orbEntities = m_entityManager.getEntities(fancy ? "orbFancy" : "orb");
        const int numOrbs = static_cast<int>(orbEntities.size());

        #pragma omp parallel for schedule(static)
        for (int i = 0; i < numOrbs; ++i)
        {
            auto orb = orbEntities[i];
            if (!m_entityManager.hasTransform(orb)) continue;

            auto& t = m_entityManager.getTransform(orb);
            const COrb& shape = m_entityManager.getOrb(orb);

            const float dx = t.pos.x - playerPos.x, dz = t.pos.z - playerPos.z;
            const float distanceSquared = dx * dx + dz * dz;
            if (isRider(orb)) continue; // Goes where the walker goes
            const bool  joins = shape.body < 0 && distanceSquared < ORB_PHYSICS_RANGE * ORB_PHYSICS_RANGE
                // Without its terrain, an orb would fall to height 0
                && m_terrainStreamer->getTileData(WCS::worldPosToAbsoluteTile({ t.pos.x, t.pos.z }, originTile));
            if (joins)
            {
                #pragma omp critical
                joining.push_back(i);
            }
            if (distanceSquared < NEARBY * NEARBY)
            {
                #pragma omp critical
                close.push_back(i);
            }

            if (shape.body < 0 && !joins)
            {
                t.pos += t.velocity * dt;
                updateOrbBobbing(orb, dt);
            }
        }

        // Threads add them in any order
        std::sort(joining.begin(), joining.end());
        std::sort(close.begin(), close.end());
        for (const int i : joining) startOrbPhysics(orbEntities[i], fancy);
        for (const int i : close)   nearby[fancy].push_back(orbEntities[i]);
    }

    updateGates(dt);
    updateOrbPhysics(dt);
    if (m_playsCharacter && m_riding == Riding::No) followCharacter();
    updateSplashes(dt);
    updateOrbEyes(dt);

    const bool shoves = m_riding != Riding::No && m_vehicles[m_ridden].vehicle->build().shovesOrbs; // They do not stop it
    for (const bool fancy : { false, true })
    {
        for (const SoAEntityHandle orb : nearby[fancy])
            if (!isRider(orb) && !shoves) addOrbCollider(orb, fancy);
    }
    updateVehicles(dt);

    // 3. PARALLEL: Physics Entities (SoA / CPhysics)
    m_entityManager.forEachPhysics([this, dt](SoAEntityHandle e, CPhysics& p) {
        if (!m_entityManager.hasTransform(e)) return;
        if ((m_playsCharacter || m_select) && e == m_player) return; // Goes where the character goes
        auto& t = m_entityManager.getTransform(e);

        if (!p.onGround)
            t.velocity.y -= p.gravity * dt;

        const sf::Vector2f start(t.pos.x, t.pos.z);
        const glm::vec3    before = toGLMVec3(t.pos);
        t.pos += t.velocity * dt;

        // Bumps their head
        const float tall    = p.isCrouching ? p.crouchHeight : p.standingHeight;
        const float ceiling = ceilingAt(before);
        if (t.velocity.y > 0.0f && t.pos.y + tall > ceiling)
        {
            t.pos.y      = std::max(before.y, ceiling - tall);
            t.velocity.y = 0.0f;
        }

        const CollisionWorld::Body body{
            .radius = p.colliderRadius,
            .feet   = t.pos.y,
            .head   = t.pos.y + tall
        };
        glm::vec3 velocity = toGLMVec3(t.velocity);
        const sf::Vector2f end = m_collision.slide(start, { t.pos.x, t.pos.z }, dt, body, velocity);
        t.pos      = { end.x, t.pos.y, end.y };
        t.velocity = { velocity.x, velocity.y, velocity.z };

        // Swimming sees to that itself
        float friction = p.isSwimming ? 0.0f : p.onGround ? p.groundFriction : p.airFriction;
        t.velocity.x *= std::max(0.0f, 1.0f - friction * dt);
        t.velocity.z *= std::max(0.0f, 1.0f - friction * dt);

        float groundY = floorAt(t.pos.x, std::max(before.y, t.pos.y), t.pos.z);
        const float groundSkin = 0.1f;

        if (t.pos.y < groundY)
        {
            t.pos.y = groundY;
            if (t.velocity.y < 0.0f)
            {
                t.velocity.y = 0.0f;
                p.onGround = !p.isSwimming;
            }
        }
        else if (p.isSwimming)
        {
            p.onGround = false;
        }
        else if (t.pos.y <= groundY + groundSkin)
        {
            p.onGround = true;
        }
        else
        {
            p.onGround = false;
        }
    });
}

namespace {
constexpr float FLOATING_DEPTH = 1.30f; // Metres of the player under water when they float
constexpr float EYES_ABOVE_SEA = 0.30f; // Metres, unless they dive
constexpr float HEADLAMP_INTENSITY = 2.0f;
constexpr float STRETCHED_OUT  = 1.20f; // Metres by which the eyes of a diver are closer to the lowest part of them
}

SoAEntityHandle Scene_IC_Camp::addCharacter(int kind, const sf::Vector3f& feet, glm::vec2 ahead)
{
    float top = 0.0f; // Radii above the centre
    for (const OrbPart& part : m_orbFancyParts.at(kind))
        top = std::max(top, part.centre.y + glm::length(glm::vec3(part.semiAxes[0].y, part.semiAxes[1].y, part.semiAxes[2].y)));
    const float radius = CHARACTER_HEIGHT / (1.0f + top);

    CTransform3D t(feet + sf::Vector3f(0.0f, radius, 0.0f));
    t.setOrientation(Heading::facing(ahead));

    const SoAEntityHandle character = m_entityManager.addEntity("orbFancy");
    m_entityManager.addTransform(character, t);
    m_entityManager.addOrb(character, COrb(radius));
    m_entityManager.addBob(character, CBob(0.0f, 0.0f, 0.0f));
    m_entityManager.addEyes(character, CEyes());
    m_entityManager.getOrb(character).speciesIdx = kind;
    return character;
}

void Scene_IC_Camp::removeCharacter(SoAEntityHandle character)
{
    const int body = m_entityManager.getOrb(character).body;
    if (body >= 0) removeOrbBody(body);
    m_entityManager.destroyEntity(character);
}

void Scene_IC_Camp::becomeCharacter(int kind)
{
    if (m_playsCharacter) leaveCharacter();

    const CTransform3D    player    = m_entityManager.getTransform(m_player);
    const SoAEntityHandle character = addCharacter(kind, player.pos, Heading::of(player.orientation()));
    m_entityManager.getTransform(character).velocity = player.velocity;
    playAs(character, kind);
}

void Scene_IC_Camp::playAs(SoAEntityHandle character, int kind)
{
    // Nobody is on foot any more
    auto& stance = m_entityManager.getPhysics(m_player);
    stance.onGround   = stance.isCrouching = stance.isSprinting = stance.isSwimming = false;
    stance.waterDepth = 0.0f;
    m_isDiving        = m_eyesUnder = false;
    m_crouchFactor    = m_diveFactor = m_eyeLift = 0.0f;
    m_cameraBobOffset = { 0.0f, 0.0f, 0.0f };

    m_character      = character;
    m_characterKind  = kind;
    m_playsCharacter = true;

    const glm::quat orientation = m_entityManager.getTransform(character).orientation();
    const glm::vec2 ahead       = Heading::of(orientation);
    m_characterControl.reset(ahead);
    m_followCamera.place(characterSubject(), Heading::facing(ahead));
    m_lampYaw   = std::atan2(-ahead.x, -ahead.y);
    m_lampSlope = 0.0f;
}

void Scene_IC_Camp::leaveCharacter()
{
    if (!m_playsCharacter || m_riding != Riding::No) return;

    auto& player = m_entityManager.getTransform(m_player);
    player.pos.y = std::max(player.pos.y, floorAt(player.pos.x, player.pos.y, player.pos.z));
    m_playsCharacter = false;

    removeCharacter(m_character);
}

bool Scene_IC_Camp::isDirected(SoAEntityHandle e) const
{
    if (m_playsCharacter && e == m_character) return true;
    if (!m_select) return false;
    return std::ranges::any_of(m_select->candidates(), [&](const auto& candidate) { return candidate.entity == e; });
}

void Scene_IC_Camp::beginSelect()
{
    const sf::Vector3f& start = m_entityManager.getTransform(m_player).pos;
    if (!m_terrainStreamer->getTileData(WCS::worldPosToAbsoluteTile({ start.x, start.z }, m_terrainStreamer->getOriginTile()))) return;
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
    for (const SoAEntityHandle e : inTheWay) removeCharacter(e);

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
        line.insert(line.size() % 2 == 1 ? line.begin() : line.end(), std::move(candidate));
    }
    m_select->begin(std::move(line), { centre.x, ground, centre.y }, towards);
    for (auto& candidate : m_select->candidates())
    {
        const glm::vec2 spot = candidate.spot;
        candidate.entity = addCharacter(candidate.kind, { spot.x, heightAt(spot.x, spot.y), spot.y }, towards);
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
            if (!(candidate.entity == picked.entity)) removeCharacter(candidate.entity);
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
        const glm::vec3 place = m_orbPhysics.bodies()[body].position;
        candidates[i].control.update(m_orbPhysics, body, m_select->wish(i, place), toGLMVec3(normalAt(place.x, place.z)), seaAt(place.x, place.z), dt);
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

const Vehicle* Scene_IC_Camp::flownVehicle() const
{
    const bool sits = m_riding == Riding::Seated || m_riding == Riding::Stopping;
    return sits && m_vehicles[m_ridden].vehicle->build().flies ? m_vehicles[m_ridden].vehicle.get() : nullptr;
}

void Scene_IC_Camp::steerFlight(float dt)
{
    const Vehicle* plane = flownVehicle();
    if (plane == nullptr)
    {
        m_fliesByHand = false;
        m_glance      = glm::vec2(0.0f);
        m_sinceGlance = 10.0f;
        m_handView    = 0.0f;
        m_upsideDown  = 0.0f;
        if (m_riding != Riding::No) m_flightHeading = m_vehicles[m_ridden].vehicle->heading();
        return;
    }
    const auto&     input = m_entityManager.getInput(m_player);
    const glm::quat body  = plane->body().rotation;
    const glm::vec3 nose  = body * glm::vec3(0.0f, 0.0f, -1.0f);
    const float     climb = std::atan2(nose.y, std::hypot(nose.x, nose.z));

    // The mouse takes over once it is really moved, starting from where the nose points
    constexpr float MOVED = 2.0f, STEEPEST = 0.8f; // Pixels in a frame, radians
    if (m_fliesByHand && input.mouseDelta.length() > MOVED)
    {
        m_fliesByHand = false;
        m_lookingTo   = plane->heading();
        m_lookingUp   = std::clamp(climb, -STEEPEST, STEEPEST);
    }
    m_handView = std::clamp(m_handView + (m_fliesByHand && plane->isInAir() ? dt : -dt) * 2.5f, 0.0f, 1.0f);

    // Looking around lasts for as long as the stick is held, and then the view drifts back
    constexpr float ASIDE = 2.5f, UPWARDS = 0.9f, TURNING = 6.0f, RETURNING = 3.0f; // Radians, per second
    const float flips = m_game.bindings().feel.flipsLook ? -1.0f : 1.0f;
    glm::vec2 goal(input.glancing.x * ASIDE, -input.glancing.y * UPWARDS * flips);
    if (input.behind) goal = { glm::pi<float>(), 0.0f };
    const bool glances = goal != glm::vec2(0.0f);
    m_sinceGlance = glances ? 0.0f : m_sinceGlance + dt;
    m_glance += (goal - m_glance) * (1.0f - std::exp(-(glances ? TURNING : RETURNING) * dt));

    // Halfway through a loop its nose points back, but it does not fly back
    constexpr float STEEP = 1.0f, LASTING = 2.5f; // Radians, seconds
    const bool isOver = (body * glm::vec3(0.0f, 1.0f, 0.0f)).y < 0.0f;
    m_upsideDown = isOver ? m_upsideDown + dt : 0.0f;
    if (!m_fliesByHand || !(std::abs(climb) > STEEP || (isOver && m_upsideDown < LASTING))) m_flightHeading = plane->heading();

    constexpr float RUDDER = 0.6f; // Radians per second
    if (m_fliesByHand)
    {
        m_lookingTo = Heading::rotated(m_flightHeading, m_glance.x);
        m_lookingUp = std::clamp(climb * m_handView + m_glance.y, -1.2f, 1.2f);
    }
    else m_lookingTo = Heading::rotated(m_lookingTo, (static_cast<float>(input.rudderRight) - static_cast<float>(input.rudderLeft)) * RUDDER * dt);
}

void Scene_IC_Camp::steerCharacter(float dt)
{
    steerFlight(dt);
    auto& input = m_entityManager.getInput(m_player);
    constexpr float SENSITIVITY = 0.002f; // Radians per pixel, as on foot
    const bool  seesCockpit = m_riding != Riding::No && m_fromCockpit;
    const bool  flies       = m_riding != Riding::No && m_vehicles[m_ridden].vehicle->build().flies;
    const sf::Vector2f looked = this->looked(input, dt, flies);
    const float turn = looked.x * SENSITIVITY; // Clockwise
    if (m_riding != Riding::No && !m_fliesByHand)
    {
        constexpr float HIGHEST = 0.9f, LOWEST = -0.8f; // Radians
        m_lookingTo = Heading::rotated(m_lookingTo, turn);
        if (input.mouseDelta.length() > 0.5f || input.look.length() > 0.0f) m_sinceLooked = 0.0f;
        if (flies)
        {
            // Its nose follows the view, so that must not get too far ahead of it
            constexpr float FURTHEST = 1.5f; // Radians
            const glm::vec2 way  = m_vehicles[m_ridden].vehicle->heading();
            const float     away = Heading::angleTo(way, m_lookingTo);
            if (std::abs(away) > FURTHEST) m_lookingTo = Heading::rotated(way, std::copysign(FURTHEST, away));
        }
        if (seesCockpit || flies) m_lookingUp = std::clamp(m_lookingUp - looked.y * SENSITIVITY, LOWEST, HIGHEST);
        else if (!flies) m_lookingUp *= std::exp(-4.0f * dt); // Nobody aims from behind
    }

    // Pushing the mouse away sinks the camera, and pulling it back raises it.
    // Hands wander up and down while they turn, so only what goes clearly up or down counts
    constexpr float TILTING = 0.001f, WANDER = 0.35f; // Radians per pixel, share of the way sideways
    const bool  twoHands = m_riding == Riding::No && m_game.bindings().feel.leftTurns && input.look != sf::Vector2f(); // One turns, the other tilts
    const float clear = std::max(std::abs(looked.y) - (twoHands ? 0.0f : WANDER * std::abs(looked.x)), 0.0f);
    if (!seesCockpit && !flies) m_followCamera.tilt(-std::copysign(clear, looked.y) * TILTING);
    input.mouseDelta = { 0.0f, 0.0f };

    const int index = m_entityManager.getOrb(m_character).body;
    if (index < 0) return; // Its terrain has not loaded yet

    // The same as on foot: the mouse turns the character, and the keys move it ahead, back or to either side
    const glm::vec2 faced = m_characterControl.heading();
    const glm::vec2 ahead = glm::normalize(faced * std::cos(turn) + glm::vec2(-faced.y, faced.x) * std::sin(turn));
    const glm::vec2 right(-ahead.y, ahead.x);
    const sf::Vector2f course = input.course();
    glm::vec2 way = ahead * course.y + right * course.x;
    if (glm::length(way) > 1.0f) way = glm::normalize(way);

    const glm::dvec3 place = m_orbPhysics.bodies()[index].position;
    const float x = static_cast<float>(place.x), z = static_cast<float>(place.z);
    m_characterControl.update(m_orbPhysics, index, { way, input.jump, input.sprint || input.hurry, ahead }, floorNormalAt(x, static_cast<float>(place.y), z), seaAt(x, z), dt);

    if (m_characterControl.hasHopped())
    {
        constexpr float VOLUME = 22.0f;
        m_hopsLeft = !m_hopsLeft;
        AudioManager::Instance().sfx.playSound(Assets::Instance().getSound(m_hopsLeft ? "FootLeft" : "FootRight"), VOLUME);
    }
}

void Scene_IC_Camp::followCharacter()
{
    const auto& orb  = m_entityManager.getOrb(m_character);
    const auto& body = m_entityManager.getTransform(m_character);
    auto&       t    = m_entityManager.getTransform(m_player);
    if (m_riding != Riding::No)
    {
        const Vehicle& vehicle = *m_vehicles[m_ridden].vehicle;
        const glm::vec3 at = vehicle.position(), velocity = vehicle.velocity();
        t.pos      = { at.x, at.y, at.z };
        t.velocity = { velocity.x, velocity.y, velocity.z };
        t.setOrientation(Heading::facing(m_characterControl.heading()));
        return;
    }
    t.pos = body.pos - sf::Vector3f(0.0f, orb.radius, 0.0f);
    if (orb.body >= 0)
    {
        const glm::vec3& velocity = m_orbPhysics.bodies()[orb.body].velocity;
        t.velocity = { velocity.x, velocity.y, velocity.z };
    }
    t.setOrientation(Heading::facing(m_characterControl.heading()));
}

FollowCamera::Subject Scene_IC_Camp::characterSubject()
{
    const sf::Vector3f& place = m_entityManager.getTransform(m_character).pos;
    const int           index = m_entityManager.getOrb(m_character).body;

    FollowCamera::Subject subject{ .position = { place.x, place.y, place.z }, .velocity = glm::vec3(0.0f) };
    subject.heading = m_characterControl.heading();
    if (index >= 0)
    {
        const OrbBody& body = m_orbPhysics.bodies()[index];
        subject.velocity  = body.velocity;
        subject.supported = body.supported || m_characterControl.isSwimming();
    }
    if (m_riding != Riding::No)
    {
        // Without the bouncing of a walk
        const Vehicle& vehicle = *m_vehicles[m_ridden].vehicle;
        if (m_riding == Riding::Seated || m_riding == Riding::Stopping)
            subject.position = glm::dvec3(vehicle.position()) + glm::dvec3(0.0, vehicle.build().seat.y + m_entityManager.getOrb(m_character).radius, 0.0);
        subject.velocity  = vehicle.velocity();
        subject.supported = !vehicle.isInAir();
        subject.under     = glm::smoothstep(0.0f, 1.0f, m_cameraUnder);
        subject.flying    = glm::smoothstep(0.0f, 1.0f, m_cameraFlying);
        constexpr float SLOW = 5.0f; // Metres per second
        subject.climb     = std::atan2(subject.velocity.y, std::max(glm::length(Heading::flat(subject.velocity)), SLOW));
    }
    return subject;
}

void Scene_IC_Camp::updateFollowCamera(float dt)
{
    constexpr float DEEP = 1.35f, DIVING = 1.6f; // Metres, more than it plunges after a leap, and per second
    const bool dives = m_riding != Riding::No && m_vehicles[m_ridden].vehicle->depth() > DEEP;
    m_cameraUnder    = std::clamp(m_cameraUnder + (dives ? dt : -dt) * DIVING, 0.0f, 1.0f);

    const bool flies = m_riding != Riding::No && m_vehicles[m_ridden].vehicle->build().flies;
    m_cameraFlying   = std::clamp(m_cameraFlying + (flies && m_vehicles[m_ridden].vehicle->isInAir() ? dt : -dt), 0.0f, 1.0f);

    const FollowCamera::Subject subject = characterSubject();
    FollowCamera::Subject filmed = subject;
    if (flownVehicle() != nullptr)
    {
        // Quicker round the aeroplane while the pilot looks around, and for a moment after that
        constexpr float QUICKER = 3.0f, AFTER = 1.5f, FURTHER = 0.8f; // Times, seconds, share of what the pilot asks for
        filmed.heading = Heading::rotated(m_flightHeading, m_glance.x);
        filmed.climb   = subject.climb * std::cos(m_glance.x) + m_glance.y / FURTHER;
        filmed.hurry   = m_sinceGlance < AFTER ? QUICKER : 1.0f;
    }
    const float highest = m_seaLevel + m_waterSurface->highestWave();
    m_followCamera.update(filmed, {
        .floor = [&](float x, float z)
        {
            const float land = cameraFloorAt(x, z, glm::vec3(subject.position));
            return land > highest ? land : glm::mix(std::max(land, seaAt(x, z).height), land, subject.under);
        },
        .isSolid = [&](const glm::vec3& centre, float radius)
        {
            bool touches = false;
            m_collision.forEachPropContact(centre, radius, [&](const glm::vec3&, float, float) { touches = true; });
            return touches;
        },
        .surface = [&](float x, float z) { return seaAt(x, z).height; } }, dt);

    auto& camera = m_entityManager.getTransform(m_camera);
    const glm::vec3 position = m_followCamera.position();
    camera.pos = { position.x, position.y, position.z };
    camera.setOrientation(m_followCamera.orientation());

    auto& view = m_entityManager.getCamera(m_camera);
    constexpr float CLOSEST = 0.08f; // Metres
    view.nearPlane = std::clamp(m_followCamera.nearestSight(), CLOSEST, std::max(m_cameraConfig.NEAR_PLANE, CLOSEST));

    // The headlamp points where the character really faces, which lags behind where it is told to look.
    // In a roll its face tumbles, so there the lamp points where it would look
    constexpr float LAMP_TURN = 20.0f, LAMP_TILT = 5.0f; // Per second
    constexpr float UPRIGHT = 0.7f;                      // Height of its up direction
    const glm::quat attitude = m_entityManager.getTransform(m_character).orientation();
    const bool      upright  = !m_characterControl.isRolling() && (attitude * glm::vec3(0.0f, 1.0f, 0.0f)).y > UPRIGHT;
    const glm::vec2 heading  = upright ? Heading::of(attitude) : subject.heading;
    const sf::Vector3f& place   = m_entityManager.getTransform(m_player).pos;
    const glm::vec3     normal  = floorNormalAt(place.x, place.y, place.z);
    const float land  = place.y > m_seaLevel ? -(normal.x * heading.x + normal.z * heading.y) / std::max(normal.y, 0.3f) : 0.0f;
    const float slope = glm::mix(land, std::tan(subject.climb), subject.flying);
    const float left  = std::remainder(std::atan2(-heading.x, -heading.y) - m_lampYaw, 2.0f * glm::pi<float>());
    m_lampYaw   += left * (1.0f - std::exp(-LAMP_TURN * dt));
    m_lampSlope += (slope - m_lampSlope) * (1.0f - std::exp(-LAMP_TILT * dt));

    // Opens up a little with speed
    constexpr float WIDER = 0.14f, FAST = 18.0f; // Radians, metres per second
    const float wide = m_cameraConfig.FOVY + WIDER * std::min(std::hypot(subject.velocity.x, subject.velocity.z) / FAST, 1.0f);
    view.fovY += (wide - view.fovY) * (1.0f - std::exp(-4.0f * dt));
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
    if (m_riding != Riding::No)
    {
        player.radius = m_vehicles[m_ridden].vehicle->build().radius;
        player.height = m_vehicles[m_ridden].vehicle->build().height;
    }
    const bool walks = m_riding != Riding::No && !m_vehicles[m_ridden].vehicle->build().shovesOrbs;
    if ((m_playsCharacter && !walks) || m_select)
    {
        constexpr double FAR_BELOW = 10000.0; // Metres
        player.feet.y -= FAR_BELOW;
        player.walking = glm::vec2(0.0f);
    }
    return player;
}

float Scene_IC_Camp::playerEyeHeight() const
{
    if (m_riding != Riding::No) return m_vehicles[m_ridden].vehicle->build().height; // Of the driver
    if (m_playsCharacter) return CHARACTER_HEIGHT * 0.5f;
    return m_playerConfig.HEIGHT_OFFSET * (1.0f - m_crouchFactor * 0.45f) - STRETCHED_OUT * m_diveFactor;
}

bool Scene_IC_Camp::isCameraUnderwater()
{
    const sf::Vector3f& eye = m_entityManager.getTransform(m_camera).pos;
    return eye.y < m_seaLevel + m_waterSurface->highestWave() && eye.y < seaAt(eye.x, eye.z).height;
}

void Scene_IC_Camp::lookUnderwater(bool isUnderwater)
{
    glUniform4f(Uniforms::Underwater::Eye, isUnderwater ? 1.0f : 0.0f, m_seaLevel, m_lastFrameTime,
                shouldHeadlightsBeOn() ? HEADLAMP_INTENSITY : 0.0f);
}

void Scene_IC_Camp::checkPlayerDepth()
{
    auto& t    = m_entityManager.getTransform(m_player);
    auto& phys = m_entityManager.getPhysics(m_player);

    const float ground = heightAt(t.pos.x, t.pos.z);
    if (ground > m_seaLevel + m_waterSurface->highestWave())
    {
        phys.waterDepth = 0.0f;
        phys.isSwimming = false;
        m_isDiving      = false;
        return;
    }

    // For a diver, as if they stood upright with their eyes at the same height
    const OrbPhysics::Water::Surface sea = seaAt(t.pos.x, t.pos.z);
    const bool wasDry = phys.waterDepth <= 0.0f;
    phys.waterDepth   = std::max(sea.height - (t.pos.y - STRETCHED_OUT * m_diveFactor), 0.0f);

    // Waves come and go, so it takes a bit more to lift someone who stands than to keep them afloat
    const float needed = FLOATING_DEPTH + (phys.isSwimming ? -0.1f : 0.1f);
    phys.isSwimming    = sea.height - ground > needed && phys.waterDepth > 0.0f;
    m_isDiving         = m_isDiving && phys.isSwimming;

    constexpr float SPLASH_SPEED = 2.0f;
    const float     falling      = sea.velocity.y - t.velocity.y;
    if (wasDry && phys.waterDepth > 0.0f && falling > SPLASH_SPEED)
    {
        const glm::dvec3 place(t.pos.x, sea.height, t.pos.z);
        m_splashes->splash(place, 0.6f, falling);
        m_seaSounds->splash(place, 0.6f, falling);
    }
}

void Scene_IC_Camp::swim(const sf::Vector3f& forward, float dt)
{
    auto& t     = m_entityManager.getTransform(m_player);
    auto& input = m_entityManager.getInput(m_player);
    auto& phys  = m_entityManager.getPhysics(m_player);
    phys.onGround    = false;
    phys.isCrouching = false;

    const glm::vec2 ahead(forward.x, forward.z), right(-forward.z, forward.x);
    const sf::Vector2f stroke = input.course(!input.strafe);
    glm::vec2 way = ahead * stroke.y + right * stroke.x;
    if (glm::length(way) > 1.0f) way = glm::normalize(way);

    constexpr float SHARE = 0.4f, FASTER = 2.0f; // Of the walking speed
    const OrbPhysics::Water::Surface sea = seaAt(t.pos.x, t.pos.z);
    const float speed = m_playerConfig.MOVE_SPEED * SHARE * (phys.isSprinting ? FASTER : 1.0f);

    // Below the surface they go where they look, and slowly rise when they do nothing
    const float eyesBelow = sea.height - (t.pos.y + playerEyeHeight());
    if (input.crouch && !m_isDiving)
    {
        m_isDiving = true;
        m_splashes->stir({ t.pos.x, sea.height, t.pos.z }, 0.5f, 1.5f);
    }
    else if (!input.crouch && eyesBelow <= -EYES_ABOVE_SEA)
    {
        m_isDiving = false;
    }
    if (m_isDiving)
    {
        const glm::vec3 looking = t.orientation() * glm::vec3(0.0f, 0.0f, -1.0f);
        const glm::vec2 aside   = right * stroke.x;
        glm::vec3 course = looking * stroke.y + glm::vec3(aside.x, 0.0f, aside.y);
        course.y += static_cast<float>(input.jump) - static_cast<float>(input.crouch);

        constexpr float RISES = 0.4f; // Metres per second
        glm::vec3 wanted = sea.velocity * std::exp(-0.6f * std::max(eyesBelow, 0.0f)); // Waves do not reach deep
        if (glm::length(course) > 0.001f) wanted += course / std::max(glm::length(course), 1.0f) * speed;
        else                              wanted.y += RISES;

        t.velocity.y += phys.gravity * dt; // The water carries them. sMovement adds gravity
        const float yields = 1.0f - std::exp(-2.5f * dt);
        t.velocity.x += (wanted.x - t.velocity.x) * yields;
        t.velocity.y += (wanted.y - t.velocity.y) * yields;
        t.velocity.z += (wanted.z - t.velocity.z) * yields;
        return;
    }

    // 1. Along the water, which moves by itself
    glm::vec2 wanted(sea.velocity.x, sea.velocity.z);
    wanted += way * speed;
    const float follows = 1.0f - std::exp(-2.5f * dt);
    t.velocity.x += (wanted.x - t.velocity.x) * follows;
    t.velocity.z += (wanted.y - t.velocity.z) * follows;

    // 2. Up and down with the waves. sMovement adds gravity
    const float share = phys.waterDepth / FLOATING_DEPTH;
    t.velocity.y += phys.gravity * std::min(share, 1.4f) * dt;
    t.velocity.y += (sea.velocity.y - t.velocity.y) * (1.0f - std::exp(-3.0f * std::min(share, 1.0f) * dt));

    constexpr float KICK = 3.0f; // Metres per second
    if (input.jump && share > 0.9f) t.velocity.y = std::max(t.velocity.y, sea.velocity.y + KICK);
}

void Scene_IC_Camp::handlePlayerMovement(SoAEntityHandle e, float dt)
{
    if (!m_entityManager.hasTransform(e) || !m_entityManager.hasInput(e) ||
        !m_entityManager.hasPhysics(e))
        return;

    auto& t     = m_entityManager.getTransform(e);
    auto& input = m_entityManager.getInput(e);
    auto& phys  = m_entityManager.getPhysics(e);
    // === Locomotion State ===
    phys.isCrouching = input.crouch;
    phys.isSprinting = (input.sprint || input.hurry) && !phys.isCrouching;

    float moveSpeed = m_playerConfig.MOVE_SPEED;
    if (phys.isSprinting) moveSpeed *= 3.0f;
    else if (phys.isCrouching) moveSpeed *= 0.6f;

    const sf::Vector2f looked = this->looked(input, dt);
    float yawDelta   = -looked.x * 0.002f;
    float pitchDelta = -looked.y * 0.002f;
    
    if (input.strafe)
    {
        if (input.left)  yawDelta -= m_playerConfig.ROTATION_SPEED * dt;
        if (input.right) yawDelta += m_playerConfig.ROTATION_SPEED * dt;
    }
    input.mouseDelta = {0.f, 0.f};

    if (yawDelta != 0.0f)
    {
        glm::quat globalYaw = glm::angleAxis(yawDelta, glm::vec3(0.0f, 1.0f, 0.0f));
        t.setOrientation(globalYaw * t.orientation());
    }

    if (pitchDelta != 0.0f)
    {
        glm::vec3 curForward = t.orientation() * glm::vec3(0.0f, 0.0f, -1.0f);
        glm::vec3 worldUp(0.0f, 1.0f, 0.0f);
        glm::vec3 localRight = glm::normalize(glm::cross(worldUp, curForward) * -1.0f); 
        glm::quat localPitch = glm::angleAxis(pitchDelta, localRight);
        glm::quat newOrientation = localPitch * t.orientation();
        glm::vec3 testForward = newOrientation * glm::vec3(0.0f, 0.0f, -1.0f);
        if (std::abs(testForward.y) < 0.99f) 
        {
            t.setOrientation(newOrientation);
        }
    }
    
    t.setOrientation(glm::normalize(t.orientation()));
    glm::quat q = t.orientation();
    glm::vec3 f = q * glm::vec3(0.0f, 0.0f, -1.0f);
    
    sf::Vector3f flatForward(f.x, 0.0f, f.z); 
    if (std::sqrt(flatForward.x*flatForward.x + flatForward.z*flatForward.z) > 0.001f)
        flatForward = Camera::normalize(flatForward);

    // === Water ===
    // Stretching out or standing up leaves the eyes where they are
    constexpr float STRETCHES = 2.5f; // Times per second
    const float stretched = m_diveFactor;
    m_diveFactor = std::clamp(m_diveFactor + (m_isDiving ? STRETCHES : -STRETCHES) * dt, 0.0f, 1.0f);
    t.pos.y     += STRETCHED_OUT * (m_diveFactor - stretched);
    checkPlayerDepth();
    if (phys.isSwimming)
    {
        swim(flatForward, dt);
        return;
    }
    // Wading gets harder the deeper it is
    moveSpeed *= glm::mix(1.0f, 0.35f, glm::smoothstep(0.15f, FLOATING_DEPTH, phys.waterDepth));

    // === Terrain Info ===
    const glm::vec3 below = floorNormalAt(t.pos.x, t.pos.y, t.pos.z);
    sf::Vector3f normal(below.x, below.y, below.z);

    sf::Vector3f terrainForward = flatForward - normal * dot(flatForward, normal);
    if (length(terrainForward) > 0.001f)
        terrainForward = Camera::normalize(terrainForward);
    else
        terrainForward = flatForward;

    sf::Vector3f right = {-terrainForward.z, 0.0f, terrainForward.x};

    // === Slope-based speed modifier ===
    float slopeFactor = 1.0f;
    float slopeCos = dot(terrainForward, normal);
    float slopeAngle = std::acos(std::clamp(slopeCos, -1.0f, 1.0f));

    if (slopeAngle > 0.06f)   // small deadzone
    {
        float grade = std::tan(slopeAngle);

        if (slopeCos < 0.0f) // === DOWNHILL ===
        {
            slopeFactor = 1.0f + std::clamp(grade * 0.65f, 0.0f, 0.22f);
        }
        else // === UPHILL ===
        {
            slopeFactor = 1.0f - std::clamp(grade * 1.1f, 0.0f, 0.18f);
        }
    }

    moveSpeed *= slopeFactor;

    // === Movement Direction ===
    const sf::Vector2f course  = input.course(!input.strafe);
    const sf::Vector3f moveDir = terrainForward * course.y + right * course.x;
    moveSpeed *= std::min(course.length(), 1.0f); // A stick can be pushed gently

    // === Apply Movement ===
    if (length(moveDir) > 0.001f)
    {
        sf::Vector3f desired = Camera::normalize(moveDir) * moveSpeed;

        if (phys.onGround)
        {
            sf::Vector3f desiredOnPlane = desired - normal * dot(desired, normal);
            if (length(desiredOnPlane) > 0.001f)
                desiredOnPlane = Camera::normalize(desiredOnPlane) * moveSpeed;

            t.velocity.x = desiredOnPlane.x;
            t.velocity.z = desiredOnPlane.z;
        }
        else
        {
            const float airControl = 0.25f;
            t.velocity.x = std::lerp(t.velocity.x, desired.x, airControl);
            t.velocity.z = std::lerp(t.velocity.z, desired.z, airControl);
        }
    }
    else if (phys.onGround)
    {
        t.velocity.x = 0.0f;
        t.velocity.z = 0.0f;
        t.velocity.y = 0.0f;
    }

    // === Jumping ===
    if (input.jump && phys.onGround && !phys.isCrouching)
    {
        t.velocity.y = phys.jumpSpeed;
        phys.onGround = false;
    }

    // === Ground handling ===
    const float terrainHeight = floorAt(t.pos.x, t.pos.y, t.pos.z);

    if (phys.onGround)
    {
        float heightDiff = t.pos.y - terrainHeight;

        if (heightDiff < -0.2f)
        {
            t.pos.y = terrainHeight;
            t.velocity.y = 0.0f;
        }
        else if (heightDiff > 0.6f)
        {
            phys.onGround = false;
        }
        else
        {
            t.pos.y = std::lerp(t.pos.y, terrainHeight, 0.35f);
            t.velocity.y = std::min(t.velocity.y, 0.0f);
        }
    }
    else
    {
        if (t.velocity.y <= 0.0f && t.pos.y <= terrainHeight + 0.12f)
        {
            t.pos.y = terrainHeight;
            t.velocity.y = 0.0f;
            phys.onGround = true;
        }
    }
}

void Scene_IC_Camp::sGaitAndFootsteps(float dt)
{
    m_entityManager.forEachGaitCycle([this, dt](SoAEntityHandle e, CGaitCycle& gait)
    {
        if (!m_entityManager.hasTransform(e) || !m_entityManager.hasPhysics(e))
            return;

        auto& t    = m_entityManager.getTransform(e);
        auto& phys = m_entityManager.getPhysics(e);

        float horizSpeed = std::sqrt(t.velocity.x*t.velocity.x + t.velocity.z*t.velocity.z);
        float previousPhase = gait.accumulator;

        // === Advance phase (only while actually striding on the ground) ===
        if (phys.onGround && horizSpeed > 0.05f)
        {
            float speedFraction = std::clamp(horizSpeed / m_playerConfig.MOVE_SPEED, 0.0f, 3.0f);
            float rate = gait.strideRate * std::sqrt(speedFraction);
            if (phys.isCrouching) rate *= 0.625f;

            gait.accumulator = std::fmod(gait.accumulator + rate * 60.0f * dt, 1.0f);
        }
        else if (phys.isSwimming && horizSpeed > 0.5f)
        {
            constexpr float STROKES = 0.45f; // For each step on land
            gait.accumulator = std::fmod(gait.accumulator + gait.strideRate * STROKES * 60.0f * dt, 1.0f);

            const auto& input = m_entityManager.getInput(e);
            const bool isLeft = previousPhase > gait.accumulator;
            const bool isStroke = isLeft || (previousPhase < 0.5f && gait.accumulator >= 0.5f);
            if (isStroke && input.course().length() > 0.0f) m_seaSounds->stroke(isLeft, phys.isSprinting);
        }
        // else: phase holds steady — no striding while airborne or stationary.

        gait.lastPhase = previousPhase;

        // === Footstep events: edge-detect phase crossings ===
        if (horizSpeed > 1.0f && phys.onGround)
        {
            bool shouldStep = false;
            bool isLeft = false;

            if ((previousPhase > 0.8f && gait.accumulator < 0.2f) ||
                (previousPhase < 0.2f && gait.accumulator > 0.8f))
            {
                shouldStep = true; isLeft = true;
            }
            else if ((previousPhase < 0.45f && gait.accumulator >= 0.45f) ||
                     (previousPhase > 0.55f && gait.accumulator <= 0.55f))
            {
                shouldStep = true; isLeft = false;
            }

            if (shouldStep)
            {
                const std::string& soundName = isLeft ? "FootLeft" : "FootRight";
                float volume = phys.isSprinting ? 75.f : (phys.isCrouching ? 30.f : 45.f);

                // Feet splash in shallow water, and the deeper it is, the less of them there is to hear
                if (phys.waterDepth > 0.03f)
                {
                    const glm::dvec3 foot(t.pos.x, t.pos.y + phys.waterDepth, t.pos.z);
                    if (phys.waterDepth < 0.8f) m_splashes->splash(foot, 0.25f, std::min(horizSpeed * 0.35f, 3.5f));
                    m_seaSounds->wade(isLeft, phys.waterDepth, horizSpeed);
                    volume *= std::max(1.0f - phys.waterDepth / 0.6f, 0.0f);
                }
                if (volume > 0.0f)
                    AudioManager::Instance().sfx.playSound(Assets::Instance().getSound(soundName), volume);
            }
        }
    });
}

void Scene_IC_Camp::updateBob(SoAEntityHandle e, float dt, float horizSpeed=0.0f)
{
    if (!m_entityManager.hasBob(e) || !m_entityManager.hasTransform(e))
        return;

    auto& bob = m_entityManager.getBob(e);
    auto& t   = m_entityManager.getTransform(e);

    bool isPlayer = m_entityManager.getTag(e) == "player";

    if (isPlayer)
    {
        // Complex player bobbing
        float speedFraction = std::clamp(horizSpeed / m_playerConfig.MOVE_SPEED, 0.0f, 3.0f);
        float baseRate = 0.020f * std::sqrt(speedFraction);

        auto& phys = m_entityManager.getPhysics(e);
        if (phys.isCrouching)
            baseRate *= 0.625f;

        bob.accumulator = std::fmod(bob.accumulator + baseRate * 60.0f * dt, 1.0f);
    }
    else
    {
        // Simple constant-rate bobbing (orbs, etc.)
        bob.accumulator = std::fmod(bob.accumulator + bob.rate * dt, 1.0f);
    }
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
            m_waitingBridges = loadBridges(path);
        }
        else if (str == "Walker" || str == "Buggy" || str == "Watercraft" || str == "Biplane")
        {
            VehiclePlacement placement;
            placement.kind = str;
            file >> placement.offset.x >> placement.offset.y >> placement.yaw;
            m_waitingVehicles.push_back(placement);
        }
        else if (str == "OrbMovement")
        {
            file >> m_orbMovementPath;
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
            if (m_startsAsCharacter) m_characterKind = kind;
            else std::cerr << filename << ": there is no character called " << name << std::endl;
        }
        else if (str == "Fancies")
        {
            file >> m_wanderingFancies;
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
    
    std::srand(std::time(0));
    m_homeLocationXZ = WCH::hexToWorld(m_playerConfig.POSITION_X, m_playerConfig.POSITION_Z);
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
    playerTransform.setRotation(0.0f, 0.0f, 0.0f);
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

void Scene_IC_Camp::spawnOrbFauna(int hexQ, int hexR, float radius,
                                   float bobRate, float bobMagnitude,
                                   const CEyes& eyes,
                                   float yawRad, int species)
{
    const sf::Vector2f groundXZ = WCH::hexToWorld(hexQ, hexR);
    const float        groundY  = heightAt(groundXZ.x, groundXZ.y);
    const float        hoverY   = groundY + radius;

    CTransform3D t(sf::Vector3f(groundXZ.x, hoverY, groundXZ.y));
    
    float yawDeg = yawRad * (180.f / 3.14159265f);
    t.setRotation(0.0f, yawDeg, 0.0f);

    m_entityManager.queueSpawn("orb", [=](SoAEntityHandle orb, EntityManager& em) 
    {
        em.addTransform(orb, t);
        em.addOrb(orb, COrb(radius));
        em.addBob(orb, CBob(bobRate, bobMagnitude, 0.0f));
        em.addEyes(orb, eyes);
        em.getOrb(orb).speciesIdx = species;
    });
}

void Scene_IC_Camp::spawnDebugOrbs(int count)
{
    if (count <= 0) return;

    std::mt19937 rng(1337);

    // Fast 64-bit key for hex positions
    auto posToKey = [](int q, int r) -> uint64_t {
        constexpr int64_t OFFSET = 32768LL;
        return (static_cast<uint64_t>(q + OFFSET) << 32) |
               static_cast<uint64_t>(r + OFFSET);
    };

    std::unordered_set<uint64_t> occupied;

    // Hex cells within distance < 3
    const std::vector<std::pair<int, int>> neighborOffsets = {
        { 0,  0},
        { 1,  0}, { 1, -1}, { 0, -1}, {-1,  0}, {-1,  1}, { 0,  1},
        { 2,  0}, { 2, -1}, { 2, -2}, { 1, -2}, { 0, -2},
        {-1, -1}, {-2,  0}, {-2,  1}, {-2,  2}, {-1,  2}, { 0,  2}, { 1,  1}
    };

    auto isTooClose = [&](int q, int r) -> bool {
        for (const auto& [dq, dr] : neighborOffsets) {
            uint64_t key = posToKey(q + dq, r + dr);
            if (occupied.contains(key)) {
                return true;
            }
        }
        return false;
    };

    // Original distributions
    std::uniform_int_distribution<int> hexDist(-7500, 7500);
    std::uniform_real_distribution<float> radiusDist(0.2f, 1.5f);
    std::uniform_real_distribution<float> bobRateDist(0.2f, 1.0f);
    std::uniform_real_distribution<float> bobMagDist(0.05f, 0.5f);
    std::uniform_real_distribution<float> gazeDist(-1.0f, 1.0f);
    std::uniform_real_distribution<float> dilationDist(0.5f, 1.0f);
    std::uniform_real_distribution<float> closureDist(0.0f, 0.0f);
    std::uniform_real_distribution<float> yawDist(0.0f, 2.0f * 3.141592f);
    std::uniform_int_distribution<int> speciesDist(0, SPECIES_COUNT - 1);

    const int centerQ = m_playerConfig.POSITION_X;
    const int centerR = m_playerConfig.POSITION_Z;

    int spawned = 0;
    int attempts = 0;
    const int maxAttempts = count * 50;

    while (spawned < count && attempts < maxAttempts)
    {
        ++attempts;

        int hexQ = hexDist(rng) + centerQ;
        int hexR = hexDist(rng) + centerR;

        // === NEW: Height filter ===
        sf::Vector2f worldPos = WCH::hexToWorld(hexQ, hexR);
        float height = heightAt(worldPos.x, worldPos.y);

        if (height <= m_seaLevel + 1.5f) {
            continue;
        }

        // Spatial check
        if (isTooClose(hexQ, hexR)) continue;

        // Accept position
        occupied.insert(posToKey(hexQ, hexR));

        float radius = radiusDist(rng);
        float bobRate = bobRateDist(rng);
        float bobMag = bobMagDist(rng);
        float yaw = yawDist(rng);
        int species = speciesDist(rng);

        sf::Vector2f gazeDirection = { gazeDist(rng), gazeDist(rng) };
        float length = std::sqrt(gazeDirection.x * gazeDirection.x + gazeDirection.y * gazeDirection.y);
        if (length > 0.0f) {
            gazeDirection.x /= length;
            gazeDirection.y /= length;
        }

        CEyes eyes;
        eyes.gazeDirection = gazeDirection;
        eyes.pupilDilation = dilationDist(rng);
        eyes.eyelidClosure = closureDist(rng);

        spawnOrbFauna(hexQ, hexR, radius, bobRate, bobMag, eyes, yaw, species);
        ++spawned;
    }
}

// =========================================================================
// Rendering Systems & Pipeline
// =========================================================================

void Scene_IC_Camp::spawnOrbFancy(int hexQ, int hexR, int character, float radius,
                                  float bobRate, float bobMagnitude,
                                  const CEyes& eyes, float yawRad)
{
    const sf::Vector2f groundXZ = WCH::hexToWorld(hexQ, hexR);
    const float        hover    = Assets::Instance().getOrbFancyHover(character) * radius;

    // updateOrbBobbing() keeps the height up to date from here on
    CTransform3D t(sf::Vector3f(groundXZ.x, heightAt(groundXZ.x, groundXZ.y) + radius + hover, groundXZ.y));
    t.setRotation(0.0f, glm::degrees(yawRad), 0.0f);

    m_entityManager.queueSpawn("orbFancy", [=](SoAEntityHandle orb, EntityManager& em)
    {
        em.addTransform(orb, t);
        em.addOrb(orb, COrb(radius));
        em.addBob(orb, CBob(bobRate, bobMagnitude, 0.0f));
        em.addEyes(orb, eyes);
        em.getOrb(orb).speciesIdx = character;
        em.getOrb(orb).hover      = hover;
    });
}

void Scene_IC_Camp::spawnDebugFancy(int count)
{
    const int numCharacters = Assets::Instance().getOrbFancyUBO().count();
    if (count <= 0 || numCharacters == 0) return;

    // One of each in a row ahead of the player, who starts out looking towards -Z
    constexpr float ROW_DISTANCE = 12.0f;
    constexpr float ROW_SPACING  = 5.0f;  // Room for the bird's wings

    const sf::Vector3f playerPos = m_entityManager.getTransform(m_player).pos;
    const int rowCount = std::min(count, numCharacters);
    for (int i = 0; i < rowCount; ++i)
    {
        const float x = playerPos.x + (i - (rowCount - 1) * 0.5f) * ROW_SPACING;
        const sf::Vector2i hex = WCH::worldToHex(x, playerPos.z - ROW_DISTANCE);
        spawnOrbFancy(hex.x, hex.y, i, 1.0f, 0.3f, 0.1f, CEyes(), glm::pi<float>());
    }

    // The rest are scattered within a few hundred metres, so they are easy to find
    constexpr int HEX_RANGE    = 250;
    constexpr int HEX_CELL     = 6;     // At most one per cell of this many hexes
    constexpr int CLEAR_RADIUS = 20;    // Keeps the row and the player's start free

    std::mt19937 rng(4242);
    std::uniform_int_distribution<int>    cellDist(-HEX_RANGE / HEX_CELL, HEX_RANGE / HEX_CELL);
    std::uniform_int_distribution<int>    characterDist(0, numCharacters - 1);
    std::uniform_real_distribution<float> radiusDist(0.3f, 1.2f);
    std::uniform_real_distribution<float> bobRateDist(0.2f, 1.0f);
    std::uniform_real_distribution<float> bobMagDist(0.05f, 0.5f);
    std::uniform_real_distribution<float> gazeDist(-0.7f, 0.7f);
    std::uniform_real_distribution<float> dilationDist(0.5f, 1.0f);
    std::uniform_real_distribution<float> closureDist(0.0f, 0.4f);
    std::uniform_real_distribution<float> yawDist(0.0f, glm::two_pi<float>());

    std::set<std::pair<int, int>> occupied;
    int spawned = rowCount;
    for (int attempts = count * 50; spawned < count && attempts > 0; --attempts)
    {
        const int cellQ = cellDist(rng), cellR = cellDist(rng);
        const int dq = cellQ * HEX_CELL, dr = cellR * HEX_CELL;
        if (std::max({ std::abs(dq), std::abs(dr), std::abs(dq + dr) }) < CLEAR_RADIUS) continue;

        const int hexQ = m_playerConfig.POSITION_X + dq;
        const int hexR = m_playerConfig.POSITION_Z + dr;
        const sf::Vector2f worldPos = WCH::hexToWorld(hexQ, hexR);
        if (heightAt(worldPos.x, worldPos.y) <= m_seaLevel + 1.5f) continue;
        if (!occupied.emplace(cellQ, cellR).second) continue;

        CEyes eyes;
        eyes.gazeDirection = { gazeDist(rng), gazeDist(rng) };
        eyes.pupilDilation = dilationDist(rng);
        eyes.eyelidClosure = closureDist(rng);

        const int   character = characterDist(rng);
        const float radius    = radiusDist(rng);
        const float bobRate   = bobRateDist(rng);
        const float bobMag    = bobMagDist(rng);
        spawnOrbFancy(hexQ, hexR, character, radius, bobRate, bobMag, eyes, yawDist(rng));
        ++spawned;
    }
    std::cout << "Spawned " << spawned << " orb fancies" << std::endl;
}

void Scene_IC_Camp::loadProps()
{
    PropPlacements props;
    if (!m_propsPath.empty()) props = loadPropPlacements(m_propsPath);
    if (!m_fencesPath.empty())
    {
        for (auto& [name, pieces] : loadFences(m_fencesPath))
            props[name].insert(props[name].end(), pieces.begin(), pieces.end());
    }
    if (props.empty()) return;

    const TerrainManifest& manifest = m_terrainStreamer->getManifest();
    constexpr float TILE_SIZE = WCS::kTexelSizeM * WCS::kTileResolution;
    const sf::Vector2f worldSize(
        (manifest.tileBoundsLowerRight.col - manifest.tileBoundsUpperLeft.col + 1) * TILE_SIZE,
        (manifest.tileBoundsLowerRight.row - manifest.tileBoundsUpperLeft.row + 1) * TILE_SIZE);

    std::size_t total = 0;
    for (auto& [name, placements] : props)
    {
        const Model* model = Assets::Instance().getModel(name);
        if (model == nullptr)
        {
            std::cerr << "Props: no model named " << name << " in assets.txt" << std::endl;
            continue;
        }

        const std::size_t outside = std::erase_if(placements, [&](const PropPlacement& p)
        {
            const auto isOutside = [&](sf::Vector2f point)
            {
                return point.x < 0.0f || point.x >= worldSize.x || point.y < 0.0f || point.y >= worldSize.y;
            };
            return isOutside(p.position)
                || (p.footing != PropPlacement::Footing::Point && (isOutside(p.ends[0]) || isOutside(p.ends[1])));
        });
        if (outside > 0)
        {
            std::cerr << "Props: skipped " << outside << " " << name
                      << " outside the map" << std::endl;
        }

        total += placements.size();
        const auto kind = m_plantKinds.find(name);
        m_propGroups.push_back({ model, std::make_unique<ModelBatch>(*model), {}, std::move(placements),
                                 kind != m_plantKinds.end() ? kind->second.bends : 0.0f });
    }
    std::cout << "Loaded " << total << " props" << std::endl;

    placeWaitingProps();
}

/// How far a model's collision shapes reach along its X axis, in metres.
static float lengthOf(const Model& model)
{
    float length = 0.0f;
    for (const ModelCollider& shape : model.colliders())
        for (const glm::vec2& corner : shape.outline) length = std::max(length, corner.x);
    return length;
}

/// World X and Z direction in which something with this yaw in degrees points along its X axis.
static glm::vec2 directionOf(float yaw)
{
    return { std::cos(glm::radians(yaw)), -std::sin(glm::radians(yaw)) };
}

float Scene_IC_Camp::gateTilt(const Model& gate, const glm::vec3& hinge, float yaw) const
{
    const float length = lengthOf(gate);

    // The gap below the gate is enough for bumps close to the hinge
    constexpr int SAMPLES = 8, FIRST = 2;
    const glm::vec2 direction = directionOf(yaw);
    float tilt = 0.0f;
    for (int i = FIRST; i <= SAMPLES; ++i)
    {
        const float along  = length * static_cast<float>(i) / SAMPLES;
        const float ground = heightAt(hinge.x + direction.x * along, hinge.z + direction.y * along);
        if (along > 0.0f) tilt = std::max(tilt, (ground - hinge.y) / along);
    }
    return tilt;
}

bool Scene_IC_Camp::useGate()
{
    const bool  isLong  = m_riding != Riding::No && !m_vehicles[m_ridden].vehicle->build().turnsToLook;
    const float reach   = 3.0f + (isLong ? m_vehicles[m_ridden].vehicle->build().reach.y : 0.0f); // Metres from its middle
    constexpr float IN_VIEW = 0.6f; // Cosine of the angle from straight ahead
    constexpr float OPEN    = 90.0f;

    const auto& player = m_entityManager.getTransform(m_player);
    const glm::vec2 position(player.pos.x, player.pos.z);
    const sf::Vector3f forward = forwardFromTransform(player);
    const glm::vec2 ahead = m_playsCharacter ? m_characterControl.heading() : glm::normalize(glm::vec2(forward.x, forward.z));

    Gate* nearest = nullptr;
    float nearestDistance = reach;
    for (Gate& gate : m_gates)
    {
        if (std::abs(player.pos.y - gate.hinge.y) > reach) continue;

        const glm::vec2 direction = directionOf(gate.closedYaw - gate.angle);
        constexpr int SAMPLES = 16;
        for (int i = 0; i <= SAMPLES; ++i)
        {
            const float     along    = gate.length * static_cast<float>(i) / SAMPLES;
            const glm::vec2 offset   = glm::vec2(gate.hinge.x, gate.hinge.z) + direction * along - position;
            const float     distance = glm::length(offset);
            if (distance >= nearestDistance || glm::dot(offset, ahead) < distance * IN_VIEW) continue;
            nearest = &gate;
            nearestDistance = distance;
        }
    }
    if (nearest == nullptr) return false;

    if (nearest->target != 0.0f) nearest->target = 0.0f;
    else if (std::abs(nearest->angle) > 1.0f)
    {
        // It had not quite closed, so back the way it came
        nearest->target = std::copysign(OPEN, nearest->angle);
    }
    else
    {
        // Away from the player
        const glm::vec2 back = directionOf(nearest->closedYaw - 90.0f);
        const bool behind = glm::dot(position - glm::vec2(nearest->hinge.x, nearest->hinge.z), back) > 0.0f;
        nearest->target = behind ? -OPEN : OPEN;
    }
    return true;
}

void Scene_IC_Camp::turnGate(Gate& gate, float angle, float turning)
{
    PropGroup& group = m_propGroups[gate.group];
    const float yaw  = gate.closedYaw - angle;

    ModelInstance& instance = group.placed[gate.index];
    instance = ModelInstance::make(gate.hinge, glm::angleAxis(glm::radians(yaw), glm::vec3(0.0f, 1.0f, 0.0f)),
                                   instance.positionAndScale.w, instance.stretchAndRise.x,
                                   gateTilt(*group.model, gate.hinge, yaw));
    for (std::size_t i = 0; i < gate.shapes.size(); ++i)
        m_collision.moveProp(gate.shapes[i], group.model->colliders()[i], instance, -glm::radians(turning));
    gate.angle = angle;
}

bool Scene_IC_Camp::addVehicle(const std::string& kind, glm::vec2 place, glm::vec2 heading)
{
    const Model* model = Assets::Instance().getModel(kind);
    if (model == nullptr) return false;

    const Vehicle::World world{
        .height = [this](float x, float z) { return heightAt(x, z); },
        .normal = [this](float x, float z) { return toGLMVec3(normalAt(x, z)); },
        .slide  = {},
        .seaLevel = m_seaLevel,
        .sea    = [this](float x, float z) { const auto sea = seaAt(x, z); return Vehicle::Sea{ sea.height, sea.velocity }; } };
    const auto make = [&](glm::vec2 at) -> std::unique_ptr<Vehicle>
    {
        const glm::vec3 spot(at.x, 0.0f, at.y);
        if (kind == "Watercraft") return std::make_unique<Watercraft>(Watercraft::Frame::of(*model), spot, heading, world);
        if (kind == "Biplane") return std::make_unique<Biplane>(Biplane::Frame::of(*model), spot, heading, world);
        if (kind == "Buggy") return std::make_unique<Buggy>(Buggy::Frame::of(*model), spot, heading, world);
        return std::make_unique<Walker>(Walker::Frame::of(*model), spot, heading, world);
    };

    // Rings around the place it should go to, until there is room
    const Vehicle::Build build = make(place)->build();
    const glm::vec2 reach = build.reach;
    constexpr float WINGS = 3.2f;
    const float     room  = build.flies ? WINGS : std::max(reach.x, reach.y) + 0.4f; // Metres
    constexpr float FURTHEST = 60.0f, SPACING = 1.5f;
    constexpr float LEVEL = 0.95f, DRY = 0.6f;                 // Height of the normal, metres above the sea
    const auto isClear = [&](glm::vec2 at)
    {
        const float ground = heightAt(at.x, at.y);
        constexpr float SHALLOW = 0.6f, DEEP = 1.1f; // Metres of water, so that one can wade to it
        if (build.floats ? ground > m_seaLevel - SHALLOW || ground < m_seaLevel - DEEP
                         : ground < m_seaLevel + DRY || normalAt(at.x, at.y).y < LEVEL) return false;
        bool blocked = false;
        m_collision.forEachPropContact({ at.x, ground + 0.8f, at.y }, room, [&](const glm::vec3&, float, float) { blocked = true; });
        return !blocked;
    };
    bool found = isClear(place);
    glm::vec2 spot = place;
    for (float distance = SPACING; !found && distance <= FURTHEST; distance += SPACING)
    {
        const int count = static_cast<int>(glm::two_pi<float>() * distance / SPACING);
        for (int i = 0; i < count && !found; ++i)
        {
            const float angle = glm::two_pi<float>() * static_cast<float>(i) / static_cast<float>(count);
            spot  = place + distance * glm::vec2(std::cos(angle), std::sin(angle));
            found = isClear(spot);
        }
    }
    if (!found) return false;

    ParkedVehicle parked;
    parked.vehicle = make(spot);
    parked.model   = model;
    parked.parts   = std::make_unique<ModelParts>(*model);
    const ModelInstance away = ModelInstance::make({ spot.x, -10000.0f, spot.y }, Heading::facing(heading), 1.0f);
    for (const ModelCollider& shape : model->colliders()) parked.shapes.push_back(m_collision.addProp(shape, away));
    m_vehicles.push_back(std::move(parked));
    updateVehicles(0.0f);
    return true;
}

void Scene_IC_Camp::placeWaitingVehicles()
{
    if (m_waitingVehicles.empty()) return;
    const WCS::TileCoord originTile = m_terrainStreamer->getOriginTile();
    std::erase_if(m_waitingVehicles, [&](const VehiclePlacement& placement)
    {
        const glm::vec2 place = glm::vec2(m_homeLocationXZ.x, m_homeLocationXZ.y) + placement.offset;
        if (!m_terrainStreamer->getTileData(WCS::worldPosToAbsoluteTile({ place.x, place.y }, originTile))) return false;

        const float yaw = glm::radians(placement.yaw);
        if (!addVehicle(placement.kind, place, { -std::sin(yaw), -std::cos(yaw) }))
            std::cerr << "There is no room for a " << placement.kind << " near " << place.x << ", " << place.y << std::endl;
        return true;
    });
}

bool Scene_IC_Camp::useVehicle()
{
    if (!m_playsCharacter) return false;
    if (m_riding == Riding::Seated)
    {
        const Vehicle& vehicle = *m_vehicles[m_ridden].vehicle;
        if (vehicle.build().flies && isHighUp(vehicle)) return true; // Nobody gets out up here
        m_riding = Riding::Stopping;
        return true;
    }
    if (m_riding != Riding::No) return true; // Busy

    constexpr float REACH = 1.5f, IN_VIEW = 0.4f; // Metres from its end, cosine of the angle from straight ahead
    const glm::vec3 self = toGLMVec3(m_entityManager.getTransform(m_character).pos);
    float nearest = REACH;
    int   chosen  = -1;
    for (int i = 0; i < static_cast<int>(m_vehicles.size()); ++i)
    {
        const Vehicle&  vehicle  = *m_vehicles[i].vehicle;
        const glm::vec3 offset   = vehicle.position() - self;
        const float     distance = glm::length(glm::vec2(offset.x, offset.z));
        const float     away     = distance - std::max(vehicle.build().reach.x, vehicle.build().reach.y);
        if (away >= nearest || std::abs(offset.y) > 2.4f
            || glm::dot(glm::vec2(offset.x, offset.z), m_characterControl.heading()) < distance * IN_VIEW) continue;
        nearest = away;
        chosen  = i;
    }
    if (chosen < 0) return false;

    m_ridden    = chosen;
    m_riding    = Riding::Entering;
    m_hopped    = 0.0f;
    m_hopEnd    = self;
    m_hopFacing = m_entityManager.getTransform(m_character).orientation();
    m_lookingTo = m_characterControl.heading(); // A walker turns to the driver, not the other way round
    m_lookingUp = 0.0f;
    const int body = m_entityManager.getOrb(m_character).body;
    if (body >= 0) removeOrbBody(body);
    m_entityManager.getTransform(m_character).velocity = { 0.0f, 0.0f, 0.0f };
    return true;
}

glm::vec3 Scene_IC_Camp::spotBeside(const Vehicle& vehicle)
{
    constexpr float AWAY = 0.55f; // Metres from its side to the middle of the character
    const float     radius = m_entityManager.getOrb(m_character).radius;
    const glm::vec2 ahead  = vehicle.heading(), left(ahead.y, -ahead.x);
    const glm::vec2 reach  = vehicle.build().reach + AWAY;
    const glm::vec3 at     = vehicle.position();

    glm::vec3 best(0.0f);
    float     least = std::numeric_limits<float>::max();
    const float     door   = vehicle.build().door; // Behind its wings, and further away from its tail
    for (const glm::vec2 way : { left * reach.x - ahead * door, -left * reach.x - ahead * door, -ahead * (reach.y + door), ahead * reach.y })
    {
        const glm::vec2 spot = glm::vec2(at.x, at.z) + way;
        const float floating = vehicle.isAfloat() ? seaAt(spot.x, spot.y).height - radius : -1.0e9f; // Swims beside it
        const glm::vec3 centre(spot.x, std::max(floorAt(spot.x, at.y + 0.3f, spot.y), floating) + radius + 0.02f, spot.y);
        float trouble = std::abs(centre.y - radius - at.y); // Metres up or down, and far more for a prop
        m_collision.forEachPropContact(centre, radius, [&](const glm::vec3&, float depth, float) { trouble += 10.0f + depth; });
        if (trouble < least - 0.3f) { least = trouble; best = centre; }
    }
    return best;
}

void Scene_IC_Camp::updateVehicles(float dt)
{
    for (int i = 0; i < static_cast<int>(m_vehicles.size()); ++i)
    {
        ParkedVehicle& parked   = m_vehicles[i];
        Vehicle&       vehicle  = *parked.vehicle;
        const bool     isRidden = m_riding != Riding::No && i == m_ridden;
        const Vehicle::Build& build = vehicle.build();
        const bool isAfloat = vehicle.isAfloat();
        if (!isRidden && parked.isSolid && !isAfloat) continue;
        if (!isRidden && isAfloat)
        {
            // Bobs up and down as long as someone could see it. Further away the land may not even be loaded
            constexpr float SEEN = 250.0f; // Metres
            const auto& player = m_entityManager.getTransform(m_player).pos;
            if (!parked.places.empty() && glm::distance(glm::vec2(player.x, player.z), Heading::flat(vehicle.position())) > SEEN) continue;
        }

        const auto standAt = [&](const glm::vec3& place)
        {
            const ModelInstance stands = ModelInstance::make(place, Heading::facing(vehicle.heading()), 1.0f);
            for (std::size_t s = 0; s < parked.shapes.size(); ++s)
                m_collision.moveProp(parked.shapes[s], parked.model->colliders()[s], stands, 0.0f);
        };
        if (isRidden && parked.isSolid)
        {
            // The driver steers around things now, and this must not be one of them
            standAt(vehicle.position() - glm::vec3(0.0f, 10000.0f, 0.0f));
            parked.isSolid = false;
        }

        Vehicle::Wish wish;
        wish.facing = isRidden && m_riding == Riding::Entering ? m_lookingTo : vehicle.heading();
        wish.stop   = true;
        wish.open   = isRidden && (m_riding == Riding::Entering || m_riding == Riding::Leaving);
        if (isRidden && m_riding == Riding::Seated)
        {
            const auto& input = m_entityManager.getInput(m_player);
            wish.stop = false;
            // What walks goes where the stick points. Anything else has pedals, and the stick only steers
            const bool walks = build.turnsToLook && !build.flies;
            const sf::Vector2f course = input.course();
            const float pedals = static_cast<float>(input.forward) - static_cast<float>(input.backward || input.brake) + input.pedals;
            wish.way  = { course.x, walks ? course.y : std::clamp(pedals, -1.0f, 1.0f) };
            if (build.turnsToLook && glm::length(wish.way) > 1.0f) wish.way = glm::normalize(wish.way);
            wish.facing = m_lookingTo;
            wish.byHand = build.flies && m_fliesByHand;
            if (wish.byHand)
            {
                wish.stick  = { input.flying.x, input.flying.y };
                wish.rudder = static_cast<float>(input.rudderRight) - static_cast<float>(input.rudderLeft);
            }
            wish.run    = input.sprint || (walks && input.hurry);
            wish.jump   = input.jump;
            wish.dive   = input.crouch;
            constexpr float GUNS_DOWN = -0.35f, GUNS_UP = 0.6f; // Radians
            wish.aim    = build.flies ? m_lookingUp : std::clamp(m_lookingUp, GUNS_DOWN, GUNS_UP);
        }

        const Vehicle::World world{
            .height = [&](float x, float z) { return floorAt(x, vehicle.position().y, z); },
            .normal = [&](float x, float z) { return floorNormalAt(x, vehicle.position().y, z); },
            .slide  = [&](glm::vec2 from, glm::vec2 to, float step, glm::vec3& velocity)
            {
                const float feet = vehicle.position().y;
                const CollisionWorld::Body body{ .radius = build.radius, .feet = feet + 0.1f, .head = feet + build.height + 0.4f };
                const sf::Vector2f end = m_collision.slide({ from.x, from.y }, { to.x, to.y }, step, body, velocity);
                return glm::vec2(end.x, end.y);
            },
            .seaLevel = m_seaLevel,
            .sea = [this](float x, float z) { const auto sea = seaAt(x, z); return Vehicle::Sea{ sea.height, sea.velocity }; } };
        if (dt > 0.0f)
        {
            const glm::vec2 before = vehicle.heading();
            vehicle.update(wish, world, dt);

            // Bumps into a bridge from below. With as much room as slide() keeps, or that would push it aside
            constexpr float ROOM = 0.45f, BOUNCE = 0.3f; // Metres, share of the speed
            const glm::vec3 at   = vehicle.position();
            const float     over = at.y + build.height + ROOM - ceilingAt(at);
            if (over > 0.0f && at.y - over > heightAt(at.x, at.z))
                vehicle.bump({ 0.0f, -over, 0.0f }, { 0.0f, -std::max(vehicle.velocity().y, 0.0f) * (1.0f + BOUNCE), 0.0f });
            if (build.shovesOrbs && (isRidden || !vehicle.isAfloat())) shoveOrbs(vehicle);
            if (isRidden && build.flies)
            {
                m_lookingTo = Heading::rotated(m_lookingTo, vehicle.steered());
                if (m_riding == Riding::Stopping && isHighUp(vehicle)) m_riding = Riding::Seated; // Rolled off a cliff
            }
            if (isRidden && (!build.turnsToLook || (build.flies && m_riding == Riding::Entering))) lookFromVehicle(vehicle, Heading::angleTo(before, vehicle.heading()), dt);
        }
        if (isRidden) hearEngine(vehicle);
        wetVehicle(vehicle, dt);

        if (!isRidden && vehicle.isResting())
        {
            standAt(vehicle.position());
            parked.isSolid = true;
        }

        // The vertices of every object are given from the origin of the whole model, but it turns about its joint
        parked.places.clear();
        for (const ModelNode& node : parked.model->nodes())
        {
            const auto [pivot, joint] = vehicle.part(node.name);
            parked.places.push_back(ModelInstance::make(joint.position - joint.rotation * pivot, joint.rotation, 1.0f));
        }
    }
    if (m_riding != Riding::No && dt > 0.0f) carryRider(dt);
}

bool Scene_IC_Camp::isHighUp(const Vehicle& vehicle)
{
    constexpr float HIGH = 2.5f; // Metres
    const glm::vec3 at = vehicle.position();
    return vehicle.isInAir() && at.y > std::max(floorAt(at.x, at.y, at.z), m_seaLevel) + HIGH;
}

void Scene_IC_Camp::lookFromVehicle(const Vehicle& vehicle, float turned, float dt)
{
    // The view turns along. Without a hand on the mouse it goes back to the way ahead
    constexpr float PATIENCE = 1.2f, MOVING = 2.0f, EASING = 3.0f; // Seconds, metres per second, per second
    m_lookingTo    = Heading::rotated(m_lookingTo, turned);
    m_sinceLooked += dt;
    const bool isMoving = glm::length(vehicle.velocity()) > MOVING;
    if (m_riding != Riding::Entering && !(m_sinceLooked > PATIENCE && isMoving)) return;

    const float share = 1.0f - std::exp(-EASING * (m_riding == Riding::Entering ? 2.0f : 1.0f) * dt);
    m_lookingTo  = Heading::rotated(m_lookingTo, Heading::angleTo(m_lookingTo, vehicle.heading()) * share);
    m_lookingUp -= m_lookingUp * share;
}

void Scene_IC_Camp::shoveOrbs(Vehicle& vehicle)
{
    const glm::vec2 speed = Heading::flat(vehicle.velocity());
    const glm::vec2 ahead = vehicle.heading(), right(-ahead.y, ahead.x);
    const glm::vec3 at    = vehicle.position();
    const auto&     build = vehicle.build();
    constexpr float WEIGHT = 1.6f; // As that of an orb, which is its radius squared

    for (int i = 0; i < static_cast<int>(m_orbPhysics.bodies().size()); ++i)
    {
        OrbBody& orb = m_orbPhysics.bodies()[i];
        const glm::vec3 offset(orb.position - glm::dvec3(at));
        const float     radius = orb.radius;
        if (std::abs(offset.x) > radius + 2.0f || std::abs(offset.z) > radius + 2.0f
            || offset.y < -radius || offset.y > build.height + radius) continue;

        // From the nearest point of the box around it
        const glm::vec3 local(glm::dot(Heading::flat(offset), right), offset.y, glm::dot(Heading::flat(offset), ahead));
        const glm::vec3 nearest(std::clamp(local.x, -build.reach.x, build.reach.x), std::clamp(local.y, 0.2f, build.height * 0.7f),
                                std::clamp(local.z, -build.reach.y, build.reach.y));
        glm::vec3 out = local - nearest;
        float distance = glm::length(out);
        if (distance >= radius) continue;
        if (distance > 0.001f) out /= distance;
        else
        {
            // Its middle is inside: out by the nearer side
            const float side = build.reach.x - std::abs(local.x), end = build.reach.y - std::abs(local.z);
            out      = side < end ? glm::vec3(std::copysign(1.0f, local.x), 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, std::copysign(1.0f, local.z));
            distance = -std::min(side, end);
        }
        out.y = std::max(out.y, 0.0f); // Never into the ground
        const glm::vec2 level  = right * out.x + ahead * out.z;
        const glm::vec3 normal = glm::normalize(glm::vec3(level.x, out.y, level.y) + glm::vec3(0.0f, 1.0e-4f, 0.0f));

        const float share = orb.inverseMass / (orb.inverseMass + 1.0f / WEIGHT); // Of the light one
        const float depth = radius - distance;
        constexpr float SLACK = 0.02f, AT_ONCE = 0.25f; // Metres
        const float     leave = std::clamp(depth - SLACK, 0.0f, AT_ONCE);
        orb.position += glm::dvec3(normal * (leave * share));

        const float into = glm::dot(glm::vec3(speed.x, 0.0f, speed.y) - orb.velocity, normal);
        glm::vec3   change(0.0f);
        if (into > 0.0f)
        {
            constexpr float BOUNCE = 0.35f, LIFT = 0.25f, NOTICED = 1.0f; // Metres per second
            const float blow = (1.0f + BOUNCE) * into;
            m_orbPhysics.pushOff(i, normal * (blow * share) + glm::vec3(0.0f, LIFT * blow * share, 0.0f));
            change = -normal * (blow * (1.0f - share));
            if (into > NOTICED)
            {
                orb.startled = orb.shoved = true;
                orb.startledFrom = glm::dvec3(at);
            }
        }
        const glm::vec3 back = -normal * (leave * (1.0f - share));
        if (into > 0.0f || leave > 0.0f) vehicle.bump({ back.x, 0.0f, back.z }, { change.x, 0.0f, change.z });
    }
}

void Scene_IC_Camp::hearEngine(const Vehicle& vehicle)
{
    const Vehicle::Voice voice = vehicle.voice();
    if (voice.volume <= 0.0f) return;
    sf::Sound& engine = Assets::Instance().getSound("Engine");
    constexpr float VOLUME = 32.0f, HOPPING = 0.3f;
    const bool  isIn   = m_riding == Riding::Seated || m_riding == Riding::Stopping;
    const float volume = AudioManager::Instance().sfx.isMuted() ? 0.0f : VOLUME * voice.volume * (isIn ? 1.0f : HOPPING);
    engine.setPitch(voice.pitch);
    engine.setVolume(volume);
    if (engine.getStatus() == sf::Sound::Status::Playing) return;
    engine.setLooping(true);
    engine.play();
}

void Scene_IC_Camp::wetVehicle(const Vehicle& vehicle, float dt)
{
    for (const Vehicle::Step& step : vehicle.steps())
    {
        const float depth = m_seaLevel - step.place.y;
        if (depth > 0.03f)
        {
            m_splashes->splash(glm::dvec3(step.place.x, m_seaLevel, step.place.z), 0.3f, 1.0f + 2.5f * step.force);
            m_seaSounds->wade(step.isLeft, depth, 2.0f + 5.0f * step.force);
        }
        // The footsteps of a person, but lower
        constexpr float VOLUME = 70.0f, PITCH = 0.6f;
        sf::Sound& sound = Assets::Instance().getSound(step.isLeft ? "FootLeft" : "FootRight");
        sound.setPitch(PITCH);
        AudioManager::Instance().sfx.playSound(sound, VOLUME * step.force * std::clamp(1.0f - depth, 0.0f, 1.0f));
    }

    for (const Vehicle::Stir& stir : vehicle.stirs())
    {
        const auto& eye = m_entityManager.getTransform(m_camera).pos;
        if (glm::distance(glm::vec2(eye.x, eye.z), Heading::flat(stir.place)) > Splashes::REACH) continue;
        if (!stir.isSplash) m_splashes->stir(stir.place, stir.size, stir.speed);
        else
        {
            m_splashes->splash(stir.place, stir.size, stir.speed);
            m_seaSounds->splash(stir.place, stir.size, stir.speed);
        }
    }

    // Wheels throw up water all the time
    if (vehicle.build().turnsToLook || vehicle.build().floats) return;
    const glm::vec3 at    = vehicle.position();
    const float     speed = glm::length(vehicle.velocity()), depth = m_seaLevel - at.y;
    if (depth < 0.05f || speed < 1.0f) return;
    constexpr float SPACING = 0.7f; // Metres
    m_vehicleStirred += speed * dt;
    if (m_vehicleStirred < SPACING) return;
    m_vehicleStirred = 0.0f;
    m_splashesLeft   = !m_splashesLeft;
    const glm::vec2 ahead = vehicle.heading(), right(-ahead.y, ahead.x);
    const glm::vec2 wheel = Heading::flat(at) + ahead * 0.8f + right * (m_splashesLeft ? -0.75f : 0.75f);
    m_splashes->splash(glm::dvec3(wheel.x, m_seaLevel, wheel.y), 0.3f, std::min(1.0f + speed * 0.35f, 4.5f));
    m_seaSounds->wade(m_splashesLeft, depth, speed);
}

void Scene_IC_Camp::carryRider(float dt)
{
    const Vehicle& vehicle = *m_vehicles[m_ridden].vehicle;
    auto&         t      = m_entityManager.getTransform(m_character);
    const float   radius = m_entityManager.getOrb(m_character).radius;
    const glm::vec3 seat = vehicle.onBody(vehicle.build().seat + glm::vec3(0.0f, radius, 0.0f));
    const glm::quat body = vehicle.body().rotation;

    if (m_riding == Riding::Stopping && vehicle.canLeave())
    {
        m_riding    = Riding::Leaving;
        m_hopped    = 0.0f;
        m_hopEnd    = spotBeside(vehicle);
        m_hopFacing = Heading::facing(vehicle.heading());
    }

    constexpr float HOP_TIME = 0.55f, HOP_HEIGHT = 0.75f; // Seconds, metres above the straight way
    constexpr float WIDE_OPEN = 0.8f;                     // Share of the canopy's way
    const bool  isHopping = m_riding == Riding::Entering || m_riding == Riding::Leaving;
    if (!isHopping || m_hopped > 0.0f || vehicle.opening() > WIDE_OPEN) m_hopped = std::min(m_hopped + dt / HOP_TIME, 1.0f);
    const float inSeat    = !isHopping ? 1.0f : m_riding == Riding::Entering ? m_hopped : 1.0f - m_hopped;
    const float arc       = isHopping ? 4.0f * HOP_HEIGHT * m_hopped * (1.0f - m_hopped) : 0.0f;
    const glm::vec3 place = glm::mix(m_hopEnd, seat, inSeat) + glm::vec3(0.0f, arc, 0.0f);
    t.pos = { place.x, place.y, place.z };
    t.setOrientation(glm::slerp(m_hopFacing, body, glm::smoothstep(0.0f, 1.0f, inSeat)));
    m_characterControl.reset(vehicle.build().turnsToLook ? m_lookingTo : vehicle.heading());

    if (m_riding == Riding::Entering && m_hopped >= 1.0f) m_riding = Riding::Seated;
    if (m_riding == Riding::Leaving && m_hopped >= 1.0f)
    {
        // On its own again. The physics takes over with the next frame
        m_riding   = Riding::No;
        m_ridden   = -1;
        t.velocity = { 0.0f, 0.0f, 0.0f };
        m_characterControl.reset(Heading::of(t.orientation()));
        for (const char* foot : { "FootLeft", "FootRight" }) Assets::Instance().getSound(foot).setPitch(1.0f);
        Assets::Instance().getSound("Engine").stop();
    }
    followCharacter();
}

void Scene_IC_Camp::updateCockpitCamera(float dt)
{
    const bool  goesIn = m_fromCockpit && (m_riding == Riding::Entering || m_riding == Riding::Seated || m_riding == Riding::Stopping);
    constexpr float MOVE_TIME = 0.8f; // Seconds
    m_inCockpit = std::clamp(m_inCockpit + (goesIn ? dt : -dt) / MOVE_TIME, 0.0f, 1.0f);
    if (m_inCockpit <= 0.0f) return;

    // The eyes are a bit behind those of the driver, so that the rim of the cockpit is in sight
    constexpr float     FELT = 0.65f, LEANING = 0.35f; // Share of the bouncing and leaning
    auto& camera = m_entityManager.getTransform(m_camera);
    auto& view   = m_entityManager.getCamera(m_camera);
    if (m_riding != Riding::No)
    {
        const Vehicle&  vehicle = *m_vehicles[m_ridden].vehicle;
        const glm::quat body    = vehicle.body().rotation;
        const glm::quat upright = Heading::facing(vehicle.heading());
        const glm::quat leaning = glm::slerp(glm::quat(1.0f, 0.0f, 0.0f, 0.0f), body * glm::inverse(upright), LEANING);
        m_cockpitEye  = vehicle.onBody(vehicle.build().eyes) - glm::vec3(0.0f, vehicle.sway() * (1.0f - FELT), 0.0f);
        m_cockpitView = leaning * Heading::facing(m_lookingTo) * glm::angleAxis(m_lookingUp, glm::vec3(1.0f, 0.0f, 0.0f));
        if (vehicle.build().flies)
        {
            // The horizon tilts with the wings, also upside down. The view leads the nose
            const glm::vec3 nose    = body * glm::vec3(0.0f, 0.0f, -1.0f), up = body * glm::vec3(0.0f, 1.0f, 0.0f);
            const glm::vec3 level   = glm::cross(nose, glm::vec3(0.0f, 1.0f, 0.0f));
            const glm::vec3 right   = glm::length(level) > 0.01f ? glm::normalize(level) : body * glm::vec3(1.0f, 0.0f, 0.0f); // Not when it flies straight up
            const float     rolled  = std::atan2(glm::dot(up, right), glm::dot(up, glm::cross(right, nose)));
            m_cockpitView = glm::angleAxis(rolled, nose) * Heading::facing(m_lookingTo) * glm::angleAxis(m_lookingUp, glm::vec3(1.0f, 0.0f, 0.0f));
            const auto aside = [&](const glm::quat& from)
            {
                return from * glm::angleAxis(-m_glance.x, glm::vec3(0.0f, 1.0f, 0.0f)) * glm::angleAxis(m_glance.y, glm::vec3(1.0f, 0.0f, 0.0f));
            };
            if (!m_fliesByHand) m_cockpitView = aside(m_cockpitView); // Otherwise they already look there
            if (m_handView > 0.0f) m_cockpitView = glm::slerp(m_cockpitView, aside(body), glm::smoothstep(0.0f, 1.0f, m_handView));
        }
    }

    const float     in       = glm::smoothstep(0.0f, 1.0f, m_inCockpit);
    const glm::vec3 outside  = toGLMVec3(camera.pos);
    glm::vec3       position = glm::mix(outside, m_cockpitEye, in);
    if (m_inCockpit < 1.0f) position.y = std::max(position.y, floorAt(position.x, position.y, position.z) + 0.3f);
    camera.pos = { position.x, position.y, position.z };
    camera.setOrientation(glm::slerp(camera.orientation(), m_cockpitView, in));

    constexpr float NEAREST = 0.1f; // Metres
    view.nearPlane = std::min(view.nearPlane, glm::mix(view.nearPlane, NEAREST, in));
}

void Scene_IC_Camp::drawVehicles() const
{
    for (const ParkedVehicle& parked : m_vehicles) parked.parts->draw(parked.places);
}

void Scene_IC_Camp::renderGlass()
{
    // The sky map is still bound for the sea
    constexpr int SKY_MAP_UNIT = 2; // As in renderOceanGrid
    Uniforms::useProgram(m_glassProgram);
    glUniform1i(Uniforms::Ocean::SkyMap, SKY_MAP_UNIT);
    lookUnderwater(isCameraUnderwater());
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    for (const ParkedVehicle& parked : m_vehicles) parked.parts->draw(parked.places, true);
    glDepthMask(GL_TRUE);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void Scene_IC_Camp::updateGates(float dt)
{
    constexpr float FAR_END_SPEED = 2.5f;        // Metres per second
    constexpr float SPEED_UP_TIME = 0.4f;        // Seconds. It slows down again just as quickly
    constexpr float LONGEST_STEP  = 1.0f / 30.0f; // A slow frame must not swing a gate past an orb
    dt = std::min(dt, LONGEST_STEP);

    const auto& player = m_entityManager.getTransform(m_player);
    const auto& stance = m_entityManager.getPhysics(m_player);
    const sf::Vector2f playerPosition(player.pos.x, player.pos.z);
    const bool rides = m_riding != Riding::No;
    const CollisionWorld::Body body{
        .radius = rides ? m_vehicles[m_ridden].vehicle->build().radius : stance.colliderRadius,
        .feet   = player.pos.y,
        .head   = player.pos.y + (rides ? m_vehicles[m_ridden].vehicle->build().height : stance.isCrouching ? stance.crouchHeight : stance.standingHeight) };

    for (Gate& gate : m_gates)
    {
        if (gate.angle == gate.target) continue;

        const float fastest      = glm::degrees(FAR_END_SPEED / gate.length);
        const float acceleration = fastest / SPEED_UP_TIME;
        const float left         = std::abs(gate.target - gate.angle);
        gate.speed = std::min({ gate.speed + acceleration * dt, fastest,
                                std::sqrt(2.0f * acceleration * left) + acceleration * dt });

        const float before  = gate.angle;
        const float step    = std::min(gate.speed * dt, left);
        const float turning = std::copysign(gate.speed, gate.target - gate.angle);
        const bool  arrives = step == left;

        // Orbs resting against it or in its way have to notice
        m_orbPhysics.disturb(gate.hinge, gate.length);

        const auto playerOverlap = [&]
        {
            float most = 0.0f;
            if (m_playsCharacter && !rides) return most; // It counts as an orb
            for (const std::uint32_t shape : gate.shapes)
                most = std::max(most, m_collision.overlap(shape, playerPosition, body));
            return most;
        };
        const auto orbOverlap = [&](const OrbBody& orb)
        {
            float most = 0.0f;
            for (const std::uint32_t shape : gate.shapes)
                most = std::max(most, m_collision.overlap(shape, glm::vec3(orb.position), orb.radius));
            return most;
        };

        // Only what it runs into counts, not what already overlaps and is on its way out
        std::vector<std::pair<const OrbBody*, float>> orbs;
        for (const OrbBody& orb : m_orbPhysics.bodies())
        {
            if (glm::distance(orb.position, glm::dvec3(gate.hinge)) < gate.length + orb.radius)
                orbs.emplace_back(&orb, orbOverlap(orb));
        }
        const float playerBefore = playerOverlap();
        turnGate(gate, arrives ? gate.target : before + std::copysign(step, turning), arrives ? 0.0f : turning);

        constexpr float TOUCHING = 0.002f; // As in CollisionWorld, or it would nudge the player along
        constexpr float JAMMED   = 0.12f; // More than an orb that is free to move ever overlaps
        const float now = playerOverlap();
        const bool blocked = (now > TOUCHING && now > playerBefore)
            || std::any_of(orbs.begin(), orbs.end(), [&](const auto& orb)
            {
                const float overlap = orbOverlap(*orb.first);
                return overlap > JAMMED && overlap > orb.second;
            });
        if (blocked)
        {
            turnGate(gate, before, 0.0f);
            gate.speed = 0.0f;
        }
        else if (arrives) gate.speed = 0.0f;

        const PropGroup& group = m_propGroups[gate.group];
        group.batch->setInstances(group.placed);
    }
}

void Scene_IC_Camp::placeWaitingBridges()
{
    if (m_waitingBridges.empty()) return;
    const WCS::TileCoord originTile = m_terrainStreamer->getOriginTile();
    const auto hasTerrain = [&](glm::vec2 place)
    {
        return m_terrainStreamer->getTileData(WCS::worldPosToAbsoluteTile({ place.x, place.y }, originTile)) != nullptr;
    };
    std::erase_if(m_waitingBridges, [&](const BridgeLine& line)
    {
        // Also past its ends, where one gets on
        const glm::vec2 past = glm::normalize(line.to - line.from) * (Bridge::LANDING + 3.0f);
        if (!hasTerrain(line.from) || !hasTerrain(line.to) || !hasTerrain(line.from - past) || !hasTerrain(line.to + past)) return false;
        addBridge(line);
        return true;
    });
}

void Scene_IC_Camp::addBridge(const BridgeLine& line)
{
    const Bridge bridge(line, [this](float x, float z) { return heightAt(x, z); });
    const std::vector<Bridge::Piece> pieces = bridge.pieces();
    for (const Bridge::Piece& piece : pieces)
    {
        if (Assets::Instance().getModel(piece.model) != nullptr) continue;
        std::cerr << "Bridges: no model named " << piece.model << " in assets.txt" << std::endl;
        return;
    }

    std::vector<PropGroup*> changed;
    m_propGroups.reserve(m_propGroups.size() + pieces.size()); // So that the pointers stay good
    for (const Bridge::Piece& piece : pieces)
    {
        const Model* model = Assets::Instance().getModel(piece.model);
        auto group = std::ranges::find(m_propGroups, model, &PropGroup::model);
        if (group == m_propGroups.end())
            group = m_propGroups.insert(group, PropGroup{ model, std::make_unique<ModelBatch>(*model), {}, {}, 0.0f });
        group->placed.push_back(piece.place);
        for (const ModelCollider& shape : model->colliders()) m_collision.addProp(shape, piece.place);
        if (std::ranges::find(changed, &*group) == changed.end()) changed.push_back(&*group);
    }
    for (const PropGroup* group : changed) group->batch->setInstances(group->placed);
    m_bridges.push_back(bridge);
}

std::optional<Bridge::Deck> Scene_IC_Camp::deckBelow(const glm::vec3& place) const
{
    constexpr float STEP = 0.5f; // Metres below the top of the deck from which one still gets onto it
    for (const Bridge& bridge : m_bridges)
    {
        const auto deck = bridge.deckAt({ place.x, place.z });
        if (deck && place.y > deck->height - STEP && deck->height > heightAt(place.x, place.z)) return deck;
    }
    return std::nullopt;
}

std::optional<Bridge::Deck> Scene_IC_Camp::standBelow(const glm::vec3& place) const
{
    std::optional<Bridge::Deck> stand = deckBelow(place);
    const auto top = m_collision.topAt({ place.x, place.z }, place.y);
    if (top && top->height > (stand ? stand->height : heightAt(place.x, place.z))) stand = Bridge::Deck{ top->height, top->normal };
    return stand;
}

float Scene_IC_Camp::ceilingAt(const glm::vec3& place) const
{
    float lowest = std::numeric_limits<float>::max();
    if (deckBelow(place)) return lowest;
    for (const Bridge& bridge : m_bridges)
    {
        const auto deck = bridge.deckAt({ place.x, place.z });
        if (deck && place.y < deck->height) lowest = std::min(lowest, deck->height - Bridge::THICKNESS);
    }
    return lowest;
}

float Scene_IC_Camp::cameraFloorAt(float x, float z, const glm::vec3& subject) const
{
    constexpr float NEAR = 30.0f, ASIDE = 8.0f;  // Metres past an end, and to either side
    constexpr float BELOW = 0.8f, ABOVE = 5.0f;  // Metres from the deck
    float floor = heightAt(x, z);
    for (const Bridge& bridge : m_bridges)
    {
        const glm::vec2 on = { subject.x, subject.z }, at = bridge.locate(on);
        const float     above = subject.y - bridge.heightBeside(on);
        if (above < -BELOW || above > ABOVE || at.x < -NEAR || at.x > bridge.length() + NEAR || std::abs(at.y) > ASIDE) continue;

        // For someone on the deck it goes on to either side, or the camera would sink as soon as they look across it
        if (bridge.deckAt(on)) floor = std::max(floor, bridge.heightBeside({ x, z }));
        else if (const auto deck = bridge.deckAt({ x, z })) floor = std::max(floor, deck->height);
    }
    return floor;
}

void Scene_IC_Camp::placeWaitingProps()
{
    const WCS::TileCoord originTile = m_terrainStreamer->getOriginTile();

    for (PropGroup& group : m_propGroups)
    {
        const std::size_t placed = std::erase_if(group.waiting, [&](const PropPlacement& p)
        {
            const auto [x, z] = p.position;
            const auto hasTerrain = [&](sf::Vector2f point)
            {
                return m_terrainStreamer->getTileData(WCS::worldPosToAbsoluteTile(point, originTile)) != nullptr;
            };
            if (!hasTerrain(p.position)) return false;

            float height = heightAt(x, z), rise = 0.0f;
            if (p.footing != PropPlacement::Footing::Point)
            {
                const auto& [from, to] = p.ends;
                if (!hasTerrain(from) || !hasTerrain(to)) return false;

                const sf::Vector2f middle = (from + to) * 0.5f;
                const float start = heightAt(from.x, from.y), end = heightAt(to.x, to.y);
                if (p.footing == PropPlacement::Footing::Slanted) rise = (end - start) / p.length;
                else
                {
                    height = std::max({ start, end, heightAt(middle.x, middle.y) });
                    float depth = 0.0f; // How far it reaches into the ground
                    for (const ModelCollider& shape : group.model->colliders()) depth = std::max(depth, -shape.bottom);
                    if (depth > 0.0f && height - std::min(start, end) > depth)
                    {
                        std::cerr << "Props: the ground at " << middle.x << ", " << middle.y
                                  << " is too steep for a gate, so a post hangs in the air" << std::endl;
                    }
                    if (p.footing == PropPlacement::Footing::Hinged) rise = gateTilt(*group.model, { x, height, z }, p.yaw - p.swing);
                }
            }

            group.placed.push_back(ModelInstance::make(
                { x, height, z },
                glm::angleAxis(glm::radians(p.yaw - p.swing), glm::vec3(0.0f, 1.0f, 0.0f)),
                p.scale, p.stretch, rise, group.bends));
            std::vector<std::uint32_t> shapes;
            for (const ModelCollider& shape : group.model->colliders())
                shapes.push_back(m_collision.addProp(shape, group.placed.back()));

            if (p.footing == PropPlacement::Footing::Hinged)
            {
                m_gates.push_back({
                    .group     = static_cast<std::size_t>(&group - m_propGroups.data()),
                    .index     = group.placed.size() - 1,
                    .shapes    = std::move(shapes),
                    .hinge     = { x, height, z },
                    .length    = lengthOf(*group.model),
                    .closedYaw = p.yaw,
                    .angle     = p.swing,
                    .target    = p.swing });
            }
            return true;
        });
        if (placed > 0) group.batch->setInstances(group.placed);
    }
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
    for (const PropGroup& group : m_propGroups) placed += group.placed.size();
    if (placed != m_propsKeptClear)
    {
        m_propsKeptClear = placed;
        constexpr float HOME_CLEARING = 40.0f, TREE_ROOM = 2.5f, UNDER_TREES = 0.8f; // Metres
        std::vector<KeepClear> places{ { { m_homeLocationXZ.x, m_homeLocationXZ.y }, HOME_CLEARING, 0.0f } };
        for (const PropGroup& group : m_propGroups)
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
            || m_terrainStreamer->getTileData(tile) != nullptr;
    };
    const sf::Vector3f camera = m_entityManager.getTransform(m_camera).pos, player = m_entityManager.getTransform(m_player).pos;
    m_wildPlants->update({ camera.x, camera.z }, { player.x, player.z },
                         { [this](float x, float z) { return heightAt(x, z); }, m_seaLevel }, isLoaded, m_collision);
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
    if (m_playsCharacter)
    {
        updateFollowCamera(dt);
        updateCockpitCamera(dt);
        return;
    }

    auto& camTransform = m_entityManager.getTransform(m_camera);
    auto& playerTransform = m_entityManager.getTransform(m_player);
    auto& playerPhysics = m_entityManager.getPhysics(m_player);
    auto& gait = m_entityManager.getGaitCycle(m_player);
    auto& cameraData = m_entityManager.getCamera(m_camera);

    // Smooth crouch transition
    float targetCrouch = playerPhysics.isCrouching ? 1.0f : 0.0f;
    m_crouchFactor += (targetCrouch - m_crouchFactor) * 8.0f * dt;
    m_crouchFactor = std::clamp(m_crouchFactor, 0.0f, 1.0f);

    // Eye height
    float eyeHeight = playerEyeHeight();

    sf::Vector3f headPos = playerTransform.pos + sf::Vector3f(0.f, eyeHeight, 0.f);

    // =========================================================================
    // UPGRADE: Pull direction vectors straight from the player's vector cache
    // =========================================================================
    sf::Vector3f forward = playerTransform.forward();
    sf::Vector3f right   = playerTransform.right();

    float horizontalSpeed = std::sqrt(
        playerTransform.velocity.x * playerTransform.velocity.x +
        playerTransform.velocity.z * playerTransform.velocity.z
    );

    float speedFraction = std::clamp(horizontalSpeed / std::max(m_playerConfig.MOVE_SPEED, 0.0001f), 0.0f, 3.0f);
    float moveFactor = std::clamp(speedFraction, 0.0f, 1.0f);
    float phase = gait.accumulator * 6.2831853f;

    // === Bob Parameters ===
    float baseFrequency = 1.0f;

    float t = std::clamp((speedFraction - 1.0f) / 2.0f, 0.0f, 1.0f); // 0 = walk, 1 = full sprint
    float lateral = gait.lateralMagnitude;
    float vertical = gait.bobMagnitude;
    float lateralAmplitude = lateral - (0.5f * lateral) * t;
    float verticalAmplitude = vertical + (1.0f * vertical) * t;

    if (playerPhysics.isCrouching)
    {
        lateralAmplitude  *= (1.0f - m_crouchFactor * 0.45f);
        verticalAmplitude *= (1.0f - m_crouchFactor * 0.55f);
    }

    lateralAmplitude *= 0.85f;

    float lateralBob  = std::sin(phase * baseFrequency) * lateralAmplitude * moveFactor;
    float verticalBob = std::sin(phase * baseFrequency * 1.65f) * verticalAmplitude * moveFactor;

    sf::Vector3f targetBob = right * lateralBob + sf::Vector3f(0.f, verticalBob, 0.f);
    m_cameraBobOffset += (targetBob - m_cameraBobOffset) * m_bobLag;

    // =========================================================================
    // UPGRADE: Update position, match orientation, and automate the dirty state
    // =========================================================================
    camTransform.pos = headPos - (forward * m_playerConfig.EYE_OFFSET) + m_cameraBobOffset;

    // Close to the water, less of it may be cut away in front of the eyes
    cameraData.nearPlane = m_cameraConfig.NEAR_PLANE;
    if (playerPhysics.waterDepth > 0.0f)
    {
        constexpr float NEAREST = 0.2f; // Metres
        const float sea = seaAt(camTransform.pos.x, camTransform.pos.z).height;
        if (m_isDiving)                                       m_eyesUnder = true;
        else if (camTransform.pos.y >= sea + EYES_ABOVE_SEA)  m_eyesUnder = false;

        // Waves lift the eyes of a swimmer. Whoever dives slips out from under that lift
        m_eyeLift = m_eyesUnder ? m_eyeLift * std::exp(-4.0f * dt) : std::max(sea + EYES_ABOVE_SEA - camTransform.pos.y, 0.0f);
        camTransform.pos.y += m_eyeLift;

        // Even less while they pass through the surface
        constexpr float PASSING = 0.08f;
        const float above    = camTransform.pos.y - sea;
        cameraData.nearPlane = glm::mix(std::min(NEAREST, m_cameraConfig.NEAR_PLANE), m_cameraConfig.NEAR_PLANE, glm::smoothstep(0.6f, 1.4f, above));
        cameraData.nearPlane = glm::mix(std::min(PASSING, m_cameraConfig.NEAR_PLANE), cameraData.nearPlane, glm::smoothstep(0.1f, 0.3f, std::abs(above)));
    }
    else
    {
        m_eyeLift   = 0.0f;
        m_eyesUnder = false;
    }
    
    // Instead of assigning individual angles, copy the entire rotation basis!
    // If you haven't exposed a direct setter for the underlying quaternion yet, 
    // you can add `void setOrientation(const glm::quat& q) { m_orientation = q; m_isDirty = true; }`
    camTransform.setOrientation(playerTransform.orientation());

    // FOV scales continuously with speed rather than snapping on sprint state
    float targetFov = m_cameraConfig.FOVY + 0.14f * (speedFraction / 3.0f);
    targetFov -= m_crouchFactor * 0.05f;
    cameraData.fovY += (targetFov - cameraData.fovY) * 0.12f;
}

void Scene_IC_Camp::updateHUDData()
{
    auto& playerTransform = m_entityManager.getTransform(m_player);
    sf::Vector3f currentLocation = playerTransform.pos;
    sf::Vector3f forward = forwardFromTransform(playerTransform);
    forward.y = 0.f;
    forward = Camera::normalize(forward);

    float currentHeading = Astro::toDeg(-std::atan2(forward.x, forward.z));

    updateMinimapTexture();

    m_hudData.position = currentLocation;
    m_hudData.mousePos = m_cachedMousePos;
    m_hudData.leftMousePressed = m_leftMousePressed;
    m_hudData.homeLocation = sf::Vector2f(m_homeLocationXZ.x, m_homeLocationXZ.y);
    m_hudData.cameraYaw = currentHeading;
    m_hudData.headlightState = static_cast<int>(m_headlightState);
    m_hudData.headlightEnabled = shouldHeadlightsBeOn();
    m_hudData.minimapTex = m_minimapTexture;
    m_hudData.minimapTexSize = m_minimapTextureSize;
}

void Scene_IC_Camp::buildHud()
{
    m_hud = std::make_unique<HUD>(m_game.window().getSize());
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
        return m_astroState.sunDirection.y < 0.12f || m_sunIntensity < 0.5f || m_astroState.eclipse.daylight < 0.3f;
    }
}

void Scene_IC_Camp::buildVertexCube()
{
    static const float cubeVerts[] = {
        -1,-1,-1,  1,-1,-1,  1, 1,-1, -1, 1,-1, // back face
        -1,-1, 1,  1,-1, 1,  1, 1, 1, -1, 1, 1, // front face
    };

    // Every face is counterclockwise from outside, so that back faces can be culled
    static const unsigned int cubeIndices[] = {
        0,2,1,  2,0,3, // back
        4,5,6,  6,7,4, // front
        0,4,7,  7,3,0, // left
        1,6,5,  6,1,2, // right
        3,7,6,  6,2,3, // top
        0,5,4,  5,0,1  // bottom
    };

    glGenVertexArrays(1, &m_cubeVAO);
    glGenBuffers(1, &m_cubeVBO);
    glGenBuffers(1, &m_cubeEBO);

    glBindVertexArray(m_cubeVAO);

    // Vertex positions
    glBindBuffer(GL_ARRAY_BUFFER, m_cubeVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(cubeVerts), cubeVerts, GL_STATIC_DRAW);

    glVertexAttribPointer(
        0,          // location = 0 in your vert shader
        3,          // vec3
        GL_FLOAT,
        GL_FALSE,
        3 * sizeof(float),  // tightly packed
        (void*)0
    );
    glEnableVertexAttribArray(0);

    // Per-instance orb data (locations 1-5)
    m_orbInstances.attachToBoundVertexArray();

    // Index buffer
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_cubeEBO);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(cubeIndices), cubeIndices, GL_STATIC_DRAW);

    // The same cube again, with the orb fancy instances
    glGenVertexArrays(1, &m_fancyVAO);
    glBindVertexArray(m_fancyVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_cubeVBO);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glEnableVertexAttribArray(0);
    m_fancyInstances.attachToBoundVertexArray();
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_cubeEBO);

    glBindVertexArray(0);
}

void Scene_IC_Camp::initializeSkyCubemap()
{

    m_skyCubemapHandle = Assets::Instance().getCubemap("NightSky");
    m_skyCubemapReady  = (m_skyCubemapHandle != 0);

    if (!m_skyCubemapReady)
        std::cerr << "Sky cubemap 'NightSky' not found in Assets; falling back to procedural sky." << std::endl;
}

void Scene_IC_Camp::initializeShadowMap(unsigned int size) 
{
    m_shadowMapSize = size;

    glGenTextures(1, &m_shadowDepthTexArray);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_shadowDepthTexArray);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT32F,
                 size, size, NUM_CASCADES, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float borderColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);

    glGenFramebuffers(1, &m_shadowFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFBO);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Scene_IC_Camp::destroyShadowMap() 
{
    if (m_shadowFBO) {
        glDeleteFramebuffers(1, &m_shadowFBO);
        glDeleteTextures(1, &m_shadowDepthTexArray);
        m_shadowFBO = 0;
        m_shadowDepthTexArray = 0;
    }
}

void Scene_IC_Camp::fitCascade(int cascade)
{
    const auto& camTransform = m_entityManager.getTransform(m_camera);
    const auto& camData      = m_entityManager.getCamera(m_camera);
    const glm::dvec3 eye(camTransform.pos.x, camTransform.pos.y, camTransform.pos.z);
    const glm::dvec3 forward(toGLMVec3(camTransform.forward()));

    // The smallest sphere around the view as far as the cascade's end. Its size depends only on the
    // lens. Were it to change with the camera, so would the texels, and shadow edges would crawl.
    // The far cascade is centred on the camera instead, so that turning round does not move it.
    const bool   isFar   = cascade == FAR_CASCADE;
    const double end     = CASCADE_ENDS[cascade];
    const double tangent = std::tan(camData.fovY * 0.5);
    const double corner  = tangent * tangent * (1.0 + double(camData.aspectRatio) * camData.aspectRatio);
    const double ahead   = isFar ? 0.0 : end * std::min(1.0, 0.5 * (1.0 + corner));
    const double toEdge  = std::sqrt((end - ahead) * (end - ahead) + corner * end * end);

    constexpr double SPARE_TEXELS = 4.0; // On each side, for the filter and for snapping
    const double radius = (isFar ? end : std::max(toEdge, ahead)) * (1.0 + 2.0 * SPARE_TEXELS / m_shadowMapSize);
    const double texel  = radius * 2.0 / m_shadowMapSize;

    // Rows are the light's right, up and backward directions. Doubles, as world coordinates are large
    const glm::dvec3 away  = -glm::dvec3(m_shadowSunDirection);
    const glm::dvec3 hint  = std::abs(away.y) > 0.99 ? glm::dvec3(0.0, 0.0, 1.0) : glm::dvec3(0.0, 1.0, 0.0);
    const glm::dvec3 right = glm::normalize(glm::cross(away, hint));
    const glm::dmat3 toLight = glm::transpose(glm::dmat3(right, glm::cross(right, away), -away));

    // Moving in whole texels keeps the texels in the same places on the ground. The far cascade
    // moves in larger steps, so that it seldom has to be drawn again
    constexpr double FAR_STEP = 64.0; // Texels
    const double step = isFar ? texel * FAR_STEP : texel;
    const glm::dvec3 centre = glm::floor(toLight * (eye + forward * ahead) / step) * step;

    // Reaches far towards the sun, so that hills there still cast their shadows
    const double towardsSun = isFar ? 4000.0 : 2000.0;
    const double depthRange = radius * 2.0 + towardsSun;

    // From positions relative to the camera, as floats are too coarse for world coordinates
    const glm::dvec3 eyeOffset = toLight * eye - centre;
    const glm::dvec3 scale(1.0 / radius, 1.0 / radius, -2.0 / depthRange);
    glm::dmat4 lightViewProj(glm::dmat3(glm::scale(glm::dmat4(1.0), scale)) * toLight);
    lightViewProj[3] = glm::dvec4(eyeOffset * scale, 1.0);
    lightViewProj[3].z += (radius + towardsSun) * 2.0 / depthRange - 1.0;

    m_lightViewProjCascades[cascade] = glm::mat4(lightViewProj);
    m_cascadeCentres[cascade]        = centre;
    m_texelWorldSize[cascade]        = static_cast<float>(texel);
}

void Scene_IC_Camp::runShadowPass() 
{
    // 1. Setup Render State for Shadow Maps
    Uniforms::useProgram(m_terrainShadowProgram);
    glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFBO);
    glViewport(0, 0, m_shadowMapSize, m_shadowMapSize);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glCullFace(GL_BACK);

    sf::Vector2f gridOrigin = m_terrainStreamer->getVisibleGridWorldOrigin();
    glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin,
                gridOrigin.x, gridOrigin.y);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainStreamer->getOrUploadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainHeightArray, 0);

    constexpr float kTileWorldSize =
        WorldCoordinates::Square::kTexelSizeM * WorldCoordinates::Square::kTileResolution;
    glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, kTileWorldSize);

    glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81,
                m_terrainStreamer->getActiveSliceUniforms().data());

    const glm::vec3 cameraPos = toGLMVec3(m_entityManager.getTransform(m_camera).pos);
    const glm::dmat4 relativeToCamera = glm::translate(glm::dmat4(1.0), -glm::dvec3(cameraPos));

    for (int cascade = 0; cascade < NUM_CASCADES; ++cascade) {
        fitCascade(cascade);
        if (cascade == FAR_CASCADE)
        {
            const FarShadowSource source{ m_cascadeCentres[cascade], m_shadowSunDirection, gridOrigin,
                                          m_terrainStreamer->getActiveSliceUniforms() };
            if (source == m_farShadowSource) continue;
            m_farShadowSource = source;
        }

        // Target the specific layer array slice on the FBO
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                   m_shadowDepthTexArray, 0, cascade);
        glClear(GL_DEPTH_BUFFER_BIT);

        // --- 1. TERRAIN SHADOWS ---
        Uniforms::useProgram(m_terrainShadowProgram);
        glDisable(GL_CULL_FACE);
        glUniformMatrix4fv(Uniforms::ShadowPass::LightViewProj,
                           1, GL_FALSE, &m_lightViewProjCascades[cascade][0][0]);
        
        const int finestLevel = cascade < NUM_FINE_SHADOW_CASCADES ? 0 : 1;
        const glm::mat4 fromWorld(glm::dmat4(m_lightViewProjCascades[cascade]) * relativeToCamera);
        m_terrainPatches->select(*m_terrainStreamer, fromWorld, cameraPos, finestLevel);
        m_terrainPatches->draw();

        // --- 2. ORB SHADOWS ---
        if (cascade != FAR_CASCADE)
        {
            Uniforms::useProgram(m_orbShadowProgram);
            glEnable(GL_CULL_FACE); // Its shader starts from where light enters the box

            glUniformMatrix4fv(Uniforms::ShadowPass::LightViewProj,
                            1, GL_FALSE, &m_lightViewProjCascades[cascade][0][0]);
            glBindVertexArray(m_cubeVAO);
            glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0, m_orbCasters[cascade]);

            // --- 3. ORB FANCY SHADOWS ---
            Uniforms::useProgram(m_orbFancyShadowProgram);
            glDisable(GL_CULL_FACE); // Its shader works from any face of the box
            Assets::Instance().getOrbFancyUBO().bind();
            glUniformMatrix4fv(Uniforms::ShadowPass::LightViewProj,
                            1, GL_FALSE, &m_lightViewProjCascades[cascade][0][0]);
            glBindVertexArray(m_fancyVAO);
            glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0, m_fancyCasters[cascade]);
            glBindVertexArray(0);

            // --- 4. PROP SHADOWS ---
            Uniforms::useProgram(m_meshShadowProgram);
            glUniformMatrix4fv(Uniforms::ShadowPass::LightViewProj,
                            1, GL_FALSE, &m_lightViewProjCascades[cascade][0][0]);
            for (const PropGroup& group : m_propGroups) group.batch->draw();
            if (m_wildPlants)
            {
                // A low sun throws the shadows of trees far. Those of grass are lost beyond the finest cascades
                constexpr float SHADOW_LENGTH = 110.0f;
                const float end = CASCADE_ENDS[cascade];
                m_wildPlants->draw({ m_lightViewProjCascades[cascade], cameraPos, end + SHADOW_LENGTH, cascade < 2 ? end + 5.0f : 0.0f });
            }
            drawVehicles();
        }
    }

    // 2. Reset Global Pipeline State
    Uniforms::useProgram(0);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Scene_IC_Camp::initSSAOKernel() 
{
    std::uniform_real_distribution<float> randomFloats(0.0f, 1.0f);
    std::default_random_engine generator;

    m_ssaoKernel.clear();
    for (unsigned int i = 0; i < m_ssaoKernelSize; ++i) {
        // 1. Generate random points in a hemisphere (z goes from 0.0 to 1.0)
        sf::Glsl::Vec3 sample(
            randomFloats(generator) * 2.0f - 1.0f,
            randomFloats(generator) * 2.0f - 1.0f,
            randomFloats(generator)
        );
        
        // Normalize to push them to the edge of the hemisphere
        // (Assuming a basic normalization helper, or do it manually)
        float len = std::sqrt(sample.x * sample.x + sample.y * sample.y + sample.z * sample.z);
        if (len > 0.0f) { sample.x /= len; sample.y /= len; sample.z /= len; }

        // 2. Scale the samples so they bunch up closer to the origin 
        // This gives better close-range occlusion details
        float scale = (float)i / (float)m_ssaoKernelSize;
        // Accelerating interpolation math: lerp(0.1f, 1.0f, scale^2)
        scale = 0.1f + (scale * scale) * (1.0f - 0.1f); 
        
        sample.x *= scale;
        sample.y *= scale;
        sample.z *= scale;

        m_ssaoKernel.push_back(sample);
    }
}

void Scene_IC_Camp::initSSAOFramebuffers() 
{
    // -------------------------------------------------------------------------
    // 1. RAW SSAO FRAMEBUFFER
    // -------------------------------------------------------------------------
    glGenFramebuffers(1, &m_ssaoPipeline.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ssaoPipeline.fbo);

    glGenTextures(1, &m_ssaoPipeline.colorTex);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.colorTex);
    
    // Drawn at half size, as four times the pixels hardly look better once blurred
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, (m_gBufferWidth + 1) / 2, (m_gBufferHeight + 1) / 2, 0, GL_RG, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    
    // Attach texture to the FBO
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_ssaoPipeline.colorTex, 0);

    // Verify FBO is complete
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cout << "SSAO Framebuffer not complete!" << std::endl;
    }

    // -------------------------------------------------------------------------
    // 2. SSAO BLUR FRAMEBUFFER
    // -------------------------------------------------------------------------
    glGenFramebuffers(1, &m_ssaoPipeline.blurFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ssaoPipeline.blurFBO);

    glGenTextures(1, &m_ssaoPipeline.blurTex);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.blurTex);
    
    // The blur brings it back to full size, and only needs a single grayscale channel
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, m_gBufferWidth, m_gBufferHeight, 0, GL_RED, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_ssaoPipeline.blurTex, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cout << "SSAO Blur Framebuffer not complete!" << std::endl;
    }

    // Restore default framebuffer binding
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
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

void Scene_IC_Camp::initSSAONoiseTexture() 
{
    std::uniform_real_distribution<float> randomFloats(0.0f, 1.0f);
    std::default_random_engine generator;

    std::vector<sf::Glsl::Vec3> ssaoNoise;
    for (unsigned int i = 0; i < 16; ++i) {
        // Rotate around the Z-axis (z is 0.0)
        sf::Glsl::Vec3 noise(
            randomFloats(generator) * 2.0f - 1.0f,
            randomFloats(generator) * 2.0f - 1.0f,
            0.0f
        );
        ssaoNoise.push_back(noise);
    }

    // Generate the OpenGL texture
    glGenTextures(1, &m_ssaoPipeline.noiseTex);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.noiseTex);
    
    // Upload raw float data (3 channels: RGB)
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB32F, 4, 4, 0, GL_RGB, GL_FLOAT, &ssaoNoise[0].x);
    
    // CRITICAL: Set wrapping to repeat so it tiles across the full screen dimensions
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Scene_IC_Camp::runSSAOPass() 
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_ssaoPipeline.fbo);
    glViewport(0, 0, (m_gBufferWidth + 1) / 2, (m_gBufferHeight + 1) / 2);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);

    Uniforms::useProgram(m_ssao);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_gNormalTex);
    glUniform1i(Uniforms::GBuffer::GNormalTex, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_gDepthTex);
    glUniform1i(Uniforms::GBuffer::GDepthTex, 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.noiseTex);
    glUniform1i(Uniforms::SSAO::NoiseTex, 2);

    // 2. Upload Kernel & Structural Parameters
    glUniform3fv(Uniforms::SSAO::KernelSample, static_cast<GLsizei>(m_ssaoKernel.size()), &m_ssaoKernel[0].x);
    glUniform1f(Uniforms::SSAO::Radius, m_debugSSAOKernelRadius);
    glUniform1f(Uniforms::SSAO::Bias, m_debugSSAOBias);
    glUniform1i(Uniforms::SSAO::SampleCount, static_cast<GLint>(m_sampleCount));

    // 3. Procedural Screen-Space Triangle Draw Call (Zero allocation overhead)
    glBindVertexArray(m_fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    
    Uniforms::useProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Scene_IC_Camp::runSSAOBlurPass() 
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_ssaoPipeline.blurFBO);
    glViewport(0, 0, m_gBufferWidth, m_gBufferHeight);
    glClear(GL_COLOR_BUFFER_BIT);

    Uniforms::useProgram(m_ssao_blur);

    // 1. Bind Input Texture Contexts
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.colorTex);
    glUniform1i(Uniforms::SSAOBlur::SSAOInput, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_gNormalTex);
    glUniform1i(Uniforms::GBuffer::GNormalTex, 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_gDepthTex);
    glUniform1i(Uniforms::GBuffer::GDepthTex, 2);

    // 2. Procedural Fullscreen Draw Call (Zero allocation overhead)
    glBindVertexArray(m_fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    Uniforms::useProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Scene_IC_Camp::initializeGBuffer(unsigned int width, unsigned int height) 
{
    m_gBufferWidth = width;
    m_gBufferHeight = height;

    // 1. Create FBO
    glGenFramebuffers(1, &m_gBufferFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_gBufferFBO);

    // Helper lambda to create generic color textures
    auto createColorTex = [&](GLuint& tex, GLenum internalFormat, GLenum attachment) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, GL_RGBA, 
                    (internalFormat == GL_RGBA16F ? GL_FLOAT : GL_UNSIGNED_BYTE), nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, tex, 0);
    };

    // 2. Provision layout attachments
    createColorTex(m_gAlbedoTex,  GL_RGBA8,   GL_COLOR_ATTACHMENT0); // GB0
    createColorTex(m_gNormalTex,  GL_RGBA16F, GL_COLOR_ATTACHMENT1); // GB1
    createColorTex(m_gIndicesTex, GL_RGBA8,   GL_COLOR_ATTACHMENT2); // GB2
    createColorTex(m_gRetroTex,   GL_RGBA8,   GL_COLOR_ATTACHMENT3); // GB3

    // 3. Depth Texture (D32F)
    glGenTextures(1, &m_gDepthTex);
    glBindTexture(GL_TEXTURE_2D, m_gDepthTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, width, height, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_gDepthTex, 0);

    // 4. Declare array of color buffers to draw to
    GLenum drawBuffers[] = { 
        GL_COLOR_ATTACHMENT0, 
        GL_COLOR_ATTACHMENT1, 
        GL_COLOR_ATTACHMENT2, 
        GL_COLOR_ATTACHMENT3 
    };
    glDrawBuffers(4, drawBuffers);

    // 5. Verify status
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "G-Buffer FBO incomplete! Status: 0x" << std::hex 
                << glCheckFramebufferStatus(GL_FRAMEBUFFER) << std::endl;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Scene_IC_Camp::destroyGBuffer() 
{
    if (m_gBufferFBO) {
        glDeleteFramebuffers(1, &m_gBufferFBO);
        glDeleteTextures(1, &m_gAlbedoTex);
        glDeleteTextures(1, &m_gNormalTex);
        glDeleteTextures(1, &m_gIndicesTex);
        glDeleteTextures(1, &m_gRetroTex);
        glDeleteTextures(1, &m_gDepthTex);

        m_gBufferFBO   = 0;
        m_gAlbedoTex   = 0;
        m_gNormalTex   = 0;
        m_gIndicesTex  = 0;
        m_gRetroTex    = 0;
        m_gDepthTex    = 0;
    }
}

void Scene_IC_Camp::initializeOrbShaderStorage()
{
    m_orbStagingBuffer.reserve(MAX_ORB_CAPACITY);
    updateOrbShaderStorage();
}

void Scene_IC_Camp::updateOrbShaderStorage()
{
    streamOrbInstances("orb",      m_orbStagingBuffer,   m_orbInstances,   MAX_ORB_CAPACITY,   m_orbCasters);
    streamOrbInstances("orbFancy", m_fancyStagingBuffer, m_fancyInstances, MAX_FANCY_CAPACITY, m_fancyCasters);
}

void Scene_IC_Camp::streamOrbInstances(const std::string& tag, std::vector<OrbData>& staging,
                                       OrbInstanceBuffer& instances, std::size_t capacity, CasterCounts& casters)
{
    static constexpr float  RADIUS           = 3072.0f;
    static constexpr float  OFFSET_DIST      = 2048.0f;
    static constexpr float  MAX_DIST_SQUARED = RADIUS * RADIUS;

    const auto& playerTransform = m_entityManager.getTransform(m_player);
    const sf::Vector3f playerPos = playerTransform.pos;
    const sf::Vector3f playerFwd = playerTransform.forward();
    const sf::Vector3f sphereCenter = playerPos + (playerFwd * OFFSET_DIST);

    staging.clear();

    const auto& orbEntities = m_entityManager.getEntities(tag);
    const int numOrbs = static_cast<int>(orbEntities.size());

    // How far away an orb can be and still shade each cascade. A low sun makes long shadows
    constexpr float HIGHEST = 15.0f;  // Metres above the ground its shadow falls on
    constexpr float LONGEST = 150.0f; // Metres. Shadows longer than this may be cut short
    constexpr float MARGIN  = 10.0f;  // Metres, for the size of the orb
    const float sunHeight = std::max(m_shadowSunDirection.y, 0.01f);
    const float shadowLength = std::min(HIGHEST * std::sqrt(1.0f - sunHeight * sunHeight) / sunHeight, LONGEST);
    std::array<float, FAR_CASCADE> reachSquared;
    for (int i = 0; i < FAR_CASCADE; ++i)
    {
        const float reach = CASCADE_ENDS[i] + shadowLength + MARGIN;
        reachSquared[i] = reach * reach;
    }

    // Per-thread local buffers to avoid contention on the shared vector, one for each cascade
    std::vector<std::array<std::vector<OrbData>, NUM_CASCADES>> threadLocalBuffers;

    #pragma omp parallel
    {
        #pragma omp single
        {
            threadLocalBuffers.resize(omp_get_num_threads());
        }

        auto& localBuf = threadLocalBuffers[omp_get_thread_num()];

        #pragma omp for schedule(static)
        for (int i = 0; i < numOrbs; ++i)
        {
            const auto& orb = orbEntities[i];
            const auto& t = m_entityManager.getTransform(orb);

            const float distSquared = (t.pos - sphereCenter).lengthSquared();
            if (distSquared > MAX_DIST_SQUARED) continue;

            const auto& c    = m_entityManager.getOrb(orb);
            const auto& eyes = m_entityManager.getEyes(orb);
            const auto& f = t.forward();
            const auto& r = t.right();
            const auto& u = t.up();

            const float dx = t.pos.x - playerPos.x, dz = t.pos.z - playerPos.z;
            const auto  nearest = std::upper_bound(reachSquared.begin(), reachSquared.end(), dx * dx + dz * dz);

            localBuf[nearest - reachSquared.begin()].push_back(OrbData{
                .centreAndSpeciesIdx = { t.pos.x, t.pos.y, t.pos.z, static_cast<float>(c.speciesIdx) },
                .forwardAndRadius    = { f.x, f.y, f.z, c.radius },
                .rightPadded         = { r.x, r.y, r.z, eyes.lowerLid },
                .upPadded            = { u.x, u.y, u.z, eyes.lidSlant },
                .gazeDirDilationAndEyelidClosure = { eyes.gazeDirection.x, eyes.gazeDirection.y, eyes.pupilDilation, eyes.eyelidClosure }
            });
        }
    }

    // Merge thread-local results into the shared staging buffer, respecting the cap
    for (int cascade = 0; cascade < NUM_CASCADES; ++cascade)
    {
        for (const auto& buffers : threadLocalBuffers)
        {
            const auto& buf = buffers[cascade];
            const std::size_t toCopy = std::min(capacity - staging.size(), buf.size());
            staging.insert(staging.end(), buf.begin(), buf.begin() + toCopy);
        }
        casters[cascade] = static_cast<int>(staging.size());
    }

    instances.update(staging.data(), staging.size());
}

void Scene_IC_Camp::runTerrainPass() 
{
    sf::Vector2i hex(-1, -1);
    if (m_cursorMode) {
        sf::Vector3f worldPos = screenToWorld(m_cachedMousePos);
        hex = WCH::worldToHex(worldPos.x, worldPos.z);
    }

    sf::Vector2f gridOrigin = m_terrainStreamer->getVisibleGridWorldOrigin();
    constexpr float kTileWorldSize =
        WorldCoordinates::Square::kTexelSizeM * WorldCoordinates::Square::kTileResolution;

    const glm::mat4 viewProj =
        glm::make_mat4(Camera::getProjectionMatrix(m_entityManager.getCamera(m_camera)).data()) *
        glm::make_mat4(Camera::getViewMatrix(m_entityManager.getTransform(m_camera)).data());
    m_terrainPatches->select(*m_terrainStreamer, viewProj,
                             toGLMVec3(m_entityManager.getTransform(m_camera).pos), 0);

    if (terrainDepthPrePass)
    {
        // =========================================================================
        // PASS 1: LIGHTWEIGHT DEPTH PRE-PASS
        // =========================================================================
        Uniforms::useProgram(m_terrainDepthProgram);

        // Height Map Array required for vertex displacement
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainStreamer->getOrUploadArrayTexture());
        glUniform1i(Uniforms::SharedTerrain::TerrainHeightArray, 0);

        // Terrain Streaming Uniforms
        glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin, gridOrigin.x, gridOrigin.y);
        glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, kTileWorldSize);
        glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81,
                    m_terrainStreamer->getActiveSliceUniforms().data());

        // Disable G-Buffer color writes, enable depth write
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LEQUAL);

        m_terrainPatches->draw();
    }

    // =========================================================================
    // PASS 2: FULL SHADING / G-BUFFER FILL
    // =========================================================================
    Uniforms::useProgram(m_terrainProgram);

    // 1. Bind Texture Arrays
    // Unit 0: Height Map Array
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainStreamer->getOrUploadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainHeightArray, 0);

    // Unit 1: Diffuse Splat Array
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Assets::Instance().getTerrainDiffuseArray());
    glUniform1i(Uniforms::Terrain::TerrainDiffuseArray, 1);

    // Unit 2: Normal Splat Array
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Assets::Instance().getTerrainNormalArray());
    glUniform1i(Uniforms::Terrain::TerrainNormalArray, 2);

    // Unit 3: Road SDF Distance Field Array (ADDED)
    /*
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainStreamer->getOrUploadRoadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainRoadArray, 3);
    */

    // 2. Terrain Streaming Uniforms
    glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin, gridOrigin.x, gridOrigin.y);
    glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, kTileWorldSize);
    glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81,
                m_terrainStreamer->getActiveSliceUniforms().data());

    // 3. Structural & Geometry Tweak Uniforms
    glUniform1f(Uniforms::Terrain::SeaLevel, m_seaLevel);

    // 4. Cursor & Selection Grid Uniforms
    glUniform1i(Uniforms::Terrain::CursorMode, static_cast<int>(m_cursorMode));
    glUniform1f(Uniforms::Terrain::HexSize, m_hexSize);
    glUniform2f(Uniforms::Terrain::HoveredHex, static_cast<float>(hex.x), static_cast<float>(hex.y));
    glUniform3f(Uniforms::Terrain::GridColour, m_gridColour.r / 255.f, m_gridColour.g / 255.f, m_gridColour.b / 255.f);
    glUniform1i(Uniforms::Terrain::DrawHexGrid, static_cast<int>(m_drawHexGrid));

    // Enable G-Buffer writes. After a pre-pass the depth buffer is already final.
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(terrainDepthPrePass ? GL_FALSE : GL_TRUE);
    glDepthFunc(GL_LEQUAL);

    m_terrainPatches->draw();

    // =========================================================================
    // Cleanup / Restore Render State
    // =========================================================================
    glDepthMask(GL_TRUE);      // Restore default depth writing state
    glDepthFunc(GL_LEQUAL);    // Restore default depth test function

    // glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D_ARRAY, 0); // Cleanup Unit 3
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    Uniforms::useProgram(0);
}

void Scene_IC_Camp::initMoonTexture()
{
    // SFML can pad its textures to power-of-two sizes, which would put empty space
    // inside the 0..1 range that the sky shader samples.
    const sf::Image image = Assets::Instance().getTexture("Moon").copyToImage();

    glGenTextures(1, &m_moonTexture);
    glBindTexture(GL_TEXTURE_2D, m_moonTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, image.getSize().x, image.getSize().y, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, image.getPixelsPtr());
    glGenerateMipmap(GL_TEXTURE_2D); // The moon is much smaller on screen than its image
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

void Scene_IC_Camp::initMinimapTarget()
{
    glGenTextures(1, &m_minimapTexture);
    glBindTexture(GL_TEXTURE_2D, m_minimapTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_minimapTextureSize, m_minimapTextureSize, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &m_minimapFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_minimapFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_minimapTexture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "Minimap FBO incomplete!" << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Scene_IC_Camp::updateMinimapTexture()
{
    const sf::Vector3f playerPos = m_entityManager.getTransform(m_player).pos;
    const float texSize  = static_cast<float>(m_minimapTextureSize);  // 256
    const float center   = texSize * 0.5f;
    const float worldRadius = 2560.f;

    glBindFramebuffer(GL_FRAMEBUFFER, m_minimapFBO);
    glViewport(0, 0, m_minimapTextureSize, m_minimapTextureSize);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);

    Uniforms::useProgram(m_minimapProgram);

    // Uniforms
    glUniform2f(Uniforms::MiniMap::PlayerXZ, playerPos.x, playerPos.z);
    glUniform1f(Uniforms::MiniMap::WorldRadius, worldRadius);
    glUniform1f(Uniforms::MiniMap::SeaLevel, m_seaLevel);
    glUniform1f(Uniforms::SharedTerrain::HeightMax, m_topdownMaxHeight);

    // Bind the terrain height array texture safely to texture unit 0
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainStreamer->getOrUploadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainHeightArray, 0);

    sf::Vector2f gridOrigin = m_terrainStreamer->getVisibleGridWorldOrigin();
    glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin, gridOrigin.x, gridOrigin.y);

    constexpr float kTileWorldSize =
        WorldCoordinates::Square::kTexelSizeM * WorldCoordinates::Square::kTileResolution;
    glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, kTileWorldSize);

    glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81, m_terrainStreamer->getActiveSliceUniforms().data());

    // Draw fullscreen triangle using the zero-attribute VAO trick
    glBindVertexArray(m_fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    // Unbind shader and texture to clean up raw GL states
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    Uniforms::useProgram(0);

    // Home marker, clamped to the edge of the map
    sf::Vector2f delta = m_homeLocationXZ - sf::Vector2f(playerPos.x, playerPos.z);
    float dist = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    const float circleRadiusPx = center - 2.f;
    const float homeMarkerRadius = 5.5f;
    const float maxMarkerDist = std::max(0.f, circleRadiusPx - homeMarkerRadius - 1.f);
    const float worldToPixel = circleRadiusPx / worldRadius;

    if (dist > 0.0001f)
    {
        sf::Vector2f homePx = sf::Vector2f(center, center) + delta * worldToPixel;
        sf::Vector2f diff = homePx - sf::Vector2f(center, center);
        float markerDist = std::sqrt(diff.x * diff.x + diff.y * diff.y);
        if (markerDist > maxMarkerDist)
        {
            sf::Vector2f dir = diff / markerDist;
            homePx = sf::Vector2f(center, center) + dir * maxMarkerDist;
        }

        sf::CircleShape homeHex(homeMarkerRadius, 6);
        homeHex.setOrigin({homeMarkerRadius, homeMarkerRadius});
        homeHex.setPosition(homePx);
        homeHex.setFillColor(sf::Color(245, 225, 98, 255));
        homeHex.setOutlineThickness(1.f);
        homeHex.setOutlineColor(sf::Color(88, 70, 24, 240));
        
        Renderer2D& renderer = m_game.renderer2D();
        renderer.begin({m_minimapTextureSize, m_minimapTextureSize});
        renderer.draw(homeHex);
        renderer.end();
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Scene_IC_Camp::renderOrbCreature()
{
    // ==================== LAZY INIT ====================
    if (m_cubeVAO == 0)
        buildVertexCube();

    // ==================== PROGRAM ====================
    Uniforms::useProgram(m_OrbCreatureProgram);

    // ==================== TEXTURES ====================
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Assets::Instance().getSpeciesDiffuseArray());
    glUniform1i(Uniforms::OrbCreature::DiffuseTex, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Assets::Instance().getSpeciesNormalArray());
    glUniform1i(Uniforms::OrbCreature::NormalTex, 1);

    // ==================== DRAW ====================
    Assets::Instance().getSpeciesUBO().bind();
    glBindVertexArray(m_cubeVAO);
    glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0, m_orbInstances.count());

    // ==================== CLEANUP ====================
    glBindVertexArray(0);
    Uniforms::useProgram(0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

void Scene_IC_Camp::renderOrbFancy()
{
    if (m_cubeVAO == 0)
        buildVertexCube();

    Uniforms::useProgram(m_orbFancyProgram);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Assets::Instance().getOrbFancyTextures());
    glUniform1i(Uniforms::OrbFancy::Textures, 0);

    // Whoever drives must not block the view from the cockpit, but still casts a shadow
    int hidden = -1;
    if (m_riding != Riding::No)
    {
        const sf::Vector3f& driver = m_entityManager.getTransform(m_character).pos;
        const sf::Vector3f& eye    = m_entityManager.getTransform(m_camera).pos;
        const auto at = std::ranges::find_if(m_fancyStagingBuffer, [&](const OrbData& orb)
        {
            return glm::vec3(orb.centreAndSpeciesIdx) == toGLMVec3(driver);
        });
        const float room = m_entityManager.getOrb(m_character).radius * 1.8f;
        if (at != m_fancyStagingBuffer.end() && (eye - driver).length() < room)
            hidden = static_cast<int>(at - m_fancyStagingBuffer.begin());
    }
    glUniform1i(Uniforms::OrbFancy::Hidden, hidden);

    Assets::Instance().getSpeciesUBO().bind();
    Assets::Instance().getOrbFancyUBO().bind();
    glBindVertexArray(m_fancyVAO);
    glDrawElementsInstanced(GL_TRIANGLES, 36, GL_UNSIGNED_INT, 0, m_fancyInstances.count());

    glBindVertexArray(0);
    Uniforms::useProgram(0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
}

void Scene_IC_Camp::renderProps()
{
    Uniforms::useProgram(m_meshProgram);
    glDisable(GL_CULL_FACE); // mesh.frag lights both sides
    for (const PropGroup& group : m_propGroups) group.batch->draw();
    if (m_wildPlants)
    {
        const CTransform3D& camera = m_entityManager.getTransform(m_camera);
        const glm::mat4 view = glm::make_mat4(Camera::getViewMatrix(camera).data());
        const glm::mat4 proj = glm::make_mat4(Camera::getProjectionMatrix(m_entityManager.getCamera(m_camera)).data());
        m_wildPlants->draw({ proj * glm::mat4(glm::mat3(view)), toGLMVec3(camera.pos) });
    }
    drawVehicles();

    if (m_drawCollision)
    {
        // Wireframes over everything drawn so far
        glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
        glDepthFunc(GL_ALWAYS);
        for (const PropGroup& group : m_propGroups) group.batch->drawColliders();
        glDepthFunc(GL_LEQUAL);
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    }
    Uniforms::useProgram(0);
}

void Scene_IC_Camp::deferredLighting()
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    sf::Vector2u windowSize = m_game.window().getSize();
    glViewport(0, 0, windowSize.x, windowSize.y);
    glEnable(GL_DEPTH_TEST); // Only to write it, for the sea
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    Uniforms::useProgram(m_lightingProgram);

    if (m_lightingVAO == 0) {
        static const float quadVerts[] = {
            -1.f, -1.f,  1.f, -1.f,  1.f,  1.f,
            -1.f, -1.f,  1.f,  1.f, -1.f,  1.f,
        };
        glGenVertexArrays(1, &m_lightingVAO);
        glGenBuffers(1, &m_lightingVBO);
        glBindVertexArray(m_lightingVAO);
        glBindBuffer(GL_ARRAY_BUFFER, m_lightingVBO);
        glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glEnableVertexAttribArray(0);
        glBindVertexArray(0);
    }

    // =========================================================================
    // Bind G-Buffer Textures to Texture Units
    // =========================================================================
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_gAlbedoTex);
    glUniform1i(Uniforms::GBuffer::GAlbedoTex, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_gNormalTex);
    glUniform1i(Uniforms::GBuffer::GNormalTex, 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_gIndicesTex);
    glUniform1i(Uniforms::GBuffer::GIndicesTex, 2);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, m_gRetroTex);
    glUniform1i(Uniforms::GBuffer::GRetroTex, 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, m_gDepthTex);
    glUniform1i(Uniforms::GBuffer::GDepthTex, 4);

    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_shadowDepthTexArray);
    glUniform1i(Uniforms::Shadows::ShadowMapArray, 5);

    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.blurTex);
    glUniform1i(Uniforms::Lighting::SSAOTex, 6);

    m_clouds->bind(7, 8);
    lookUnderwater(isCameraUnderwater());

    // =========================================================================
    // Forward Light Projection & Cascade Specifics
    // =========================================================================
    glUniformMatrix4fv(Uniforms::Shadows::LightViewProj, NUM_CASCADES, GL_FALSE, &m_lightViewProjCascades[0][0][0]);
    glUniform1fv(Uniforms::Shadows::TexelWorldSize, NUM_CASCADES, m_texelWorldSize);
    glUniform1fv(Uniforms::Shadows::CascadeSplitDepths, NUM_CASCADES, CASCADE_ENDS);

    // =========================================================================
    // Bind Species & Material Tables
    // =========================================================================
    Assets::Instance().getSpeciesUBO().bind();
    Assets::Instance().getMaterialUBO().bind();

    // =========================================================================
    // Forward Player Specific Context State
    // =========================================================================
    glUniform3fv(Uniforms::Lighting::NightAmbientFloor, 1, &m_nightAmbientFloor[0]);
    // Characters to choose from are lit softly, also under a cloud
    constexpr float FILL_LIGHT = 1.2f;
    glUniform1f(Uniforms::Lighting::HeadlampIntensity, m_select ? FILL_LIGHT : HEADLAMP_INTENSITY);
    glUniform1f(Uniforms::Lighting::HeadlampRange,     200.0f);
    glUniform1f(Uniforms::Lighting::HeadlampEnabled,   m_select || shouldHeadlightsBeOn() ? 1.0f : 0.0f);

    const auto& eye = m_entityManager.getTransform(m_camera);
    glm::vec3 lamp = toGLMVec3(eye.pos);
    glm::vec3 beam = eye.orientation() * glm::vec3(0.0f, 0.0f, -1.0f);
    if (m_playsCharacter)
    {
        // On top of its head, pointing where it faces and slightly down at the ground
        constexpr float ABOVE = 0.1f, DOWN = 0.1f; // Metres, metres per metre
        lamp = toGLMVec3(m_entityManager.getTransform(m_player).pos) + glm::vec3(0.0f, CHARACTER_HEIGHT + ABOVE, 0.0f);
        beam = glm::normalize(glm::vec3(-std::sin(m_lampYaw), m_lampSlope - DOWN, -std::cos(m_lampYaw)));
        if (m_riding == Riding::Seated || m_riding == Riding::Stopping)
        {
            // In front of the lamps on the nose of the vehicle
            const Vehicle& vehicle = *m_vehicles[m_ridden].vehicle;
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
    glUniform4f(Uniforms::Lighting::HeadlampPos, lamp.x, lamp.y, lamp.z, m_playsCharacter ? GLOW : 0.0f);
    glUniform4f(Uniforms::Lighting::HeadlampDirection, beam.x, beam.y, beam.z, m_select ? 0.0f : 1.0f);

    // =========================================================================
    // Draw Fullscreen Composition Quad
    // =========================================================================
    glBindVertexArray(m_lightingVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_DEPTH_TEST);

    // ==================== CLEANUP ====================
    glBindVertexArray(0);
    Uniforms::useProgram(0);
    
    for (int i = 0; i < 9; ++i) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    
    glActiveTexture(GL_TEXTURE0); 
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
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

void Scene_IC_Camp::renderSky() 
{
    const sf::Vector2u windowSize = m_game.window().getSize();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, windowSize.x, windowSize.y);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    Uniforms::useProgram(m_skyProgram);

    // 1. Send Remaining Celestial Structural Data
    glUniform1i(Uniforms::SkyShared::UseSkyCubemap, m_skyCubemapReady);
    glUniformMatrix3fv(Uniforms::SkyShared::StarRotationMatrix, 1, GL_FALSE, &m_astroState.starRotationMatrix[0]);
    
    // 2. Bind Texture Units Deterministically
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_skyCubemapReady ? m_skyCubemapHandle : 0);
    glUniform1i(Uniforms::SkyShared::Cubemap, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_moonTexture);
    glUniform1i(Uniforms::SkyShared::MoonTexture, 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_clouds->image());
    glUniform1i(Uniforms::SkyShared::CloudImage, 2);

    // 3. Procedural Draw Call
    glBindVertexArray(m_fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    // Cleanup active bindings
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
    Uniforms::useProgram(0);
}

void Scene_IC_Camp::renderSkyMap()
{
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    m_waterSurface->beginSkyMap();
    glUniform1i(Uniforms::SkyShared::UseSkyCubemap, m_skyCubemapReady);
    glUniformMatrix3fv(Uniforms::SkyShared::StarRotationMatrix, 1, GL_FALSE, &m_astroState.starRotationMatrix[0]);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, m_skyCubemapReady ? m_skyCubemapHandle : 0);
    glUniform1i(Uniforms::SkyShared::Cubemap, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_moonTexture);
    glUniform1i(Uniforms::SkyShared::MoonTexture, 1);

    m_clouds->bindShapes(2, 3);

    glBindVertexArray(m_fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_3D, 0);
    for (int unit = 2; unit >= 1; --unit) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_CUBE_MAP, 0);

    m_waterSurface->endSkyMap();
    Uniforms::useProgram(0);
}

void Scene_IC_Camp::renderOceanGrid()
{
    GLint previousPolygonMode[2];
    glGetIntegerv(GL_POLYGON_MODE, previousPolygonMode);

    // The window's own depth buffer holds the land by now, and waves hide what is behind them
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);

    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    Uniforms::useProgram(m_oceanProgram);
    
    const bool isUnderwater = isCameraUnderwater();
    glUniform1f(Uniforms::Ocean::SeaLevel, m_seaLevel);
    lookUnderwater(isUnderwater);

    // The sea stays out of the nearest boats
    constexpr std::size_t CABINS = 4; // Must match ocean.frag
    std::vector<const Vehicle*> boats;
    for (const ParkedVehicle& parked : m_vehicles)
        if (parked.vehicle->build().floats) boats.push_back(parked.vehicle.get());
    const glm::vec3 eye = toGLMVec3(m_entityManager.getTransform(m_camera).pos);
    std::ranges::sort(boats, {}, [&](const Vehicle* boat) { return glm::distance(boat->position(), eye); });
    std::array<glm::vec4, CABINS * 2> cabins{};
    for (std::size_t i = 0; i < std::min(boats.size(), CABINS); ++i)
    {
        const Vehicle::Joint body = boats[i]->body();
        cabins[i * 2]     = glm::vec4(body.position, 1.0f);
        cabins[i * 2 + 1] = { body.rotation.x, body.rotation.y, body.rotation.z, body.rotation.w };
    }
    glUniform4fv(Uniforms::Ocean::Cabins, CABINS * 2, &cabins[0].x);

    // =========================================================================
    // Bind Textures for Ocean Pass
    // =========================================================================

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_gDepthTex);
    glUniform1i(Uniforms::GBuffer::GDepthTex, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_shadowDepthTexArray);
    glUniform1i(Uniforms::Shadows::ShadowMapArray, 1);

    m_waterSurface->bind(2, 3, 8);
    m_clouds->bind(4, 5);
    m_splashes->bind(7);

    const sf::Vector2f gridOrigin = m_terrainStreamer->getVisibleGridWorldOrigin();
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_terrainStreamer->getOrUploadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainHeightArray, 6);
    glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin, gridOrigin.x, gridOrigin.y);
    glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, static_cast<float>(WCS::kTileResolution) * WCS::kTexelSizeM);
    glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81, m_terrainStreamer->getActiveSliceUniforms().data());

    // =========================================================================
    // Feed Cascade Uniform Matrices and Configurations
    // =========================================================================

    glUniformMatrix4fv(Uniforms::Shadows::LightViewProj,
                        NUM_CASCADES, GL_FALSE, &m_lightViewProjCascades[0][0][0]);
    glUniform1fv(Uniforms::Shadows::TexelWorldSize, NUM_CASCADES, m_texelWorldSize);
    glUniform1fv(Uniforms::Shadows::CascadeSplitDepths, NUM_CASCADES, CASCADE_ENDS);

    glUniform3fv(Uniforms::Ocean::NightAmbientFloor, 1, &m_nightAmbientFloor[0]);

    GLboolean cullWasEnabled = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);

    auto& cameraTransform = m_entityManager.getTransform(m_camera);
    const glm::mat4 viewProj = glm::make_mat4(Camera::getProjectionMatrix(m_entityManager.getCamera(m_camera)).data()) *
        glm::make_mat4(Camera::getViewMatrix(m_entityManager.getTransform(m_camera)).data());
    m_seaPatches->select(viewProj, toGLMVec3(cameraTransform.pos), m_seaLevel);
    m_seaPatches->draw();
    if (!isUnderwater) m_splashes->drawDrops(m_nightAmbientFloor);
    renderGlass();
    
    // ==================== CLEANUP ====================
    glBindVertexArray(0);
    Uniforms::useProgram(0);
    if (cullWasEnabled) {
        glEnable(GL_CULL_FACE);
    }
    
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    for (const int unit : { 2, 3, 4, 5, 7, 8 }) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    
    // Core profiles only accept GL_FRONT_AND_BACK here
    glPolygonMode(GL_FRONT_AND_BACK, previousPolygonMode[0]);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

// =========================================================================
// Orb Updates
// =========================================================================

void Scene_IC_Camp::startOrbPhysics(SoAEntityHandle e, bool fancy)
{
    auto& t   = m_entityManager.getTransform(e);
    auto& orb = m_entityManager.getOrb(e);

    OrbBody body;
    body.owner    = e;
    body.position = { t.pos.x, t.pos.y, t.pos.z };
    body.velocity = toGLMVec3(t.velocity);
    body.orientation = t.orientation();
    body.parts    = fancy ? &m_orbFancyParts[orb.speciesIdx] : &m_orbParts;
    t.velocity    = { 0.0f, 0.0f, 0.0f }; // The physics keeps its own from here on

    // Caps and hair stick out past the body. Wings are left out, or flyers would be far too wide
    const bool  flies    = fancy && m_orbFancyMovements[orb.speciesIdx].flight != OrbFlight::None;
    const float sideways = fancy && !flies
        ? Assets::Instance().getOrbFancyShape(orb.speciesIdx).boundsHalfSize.y : 1.0f;
    body.radius       = orb.radius * std::max(sideways, 1.0f);
    body.groundRadius = orb.radius;
    // Just outside addOrbCollider()'s sphere. Flyers are slim, so only their true shape counts
    body.playerRadius = flies ? 0.0f : std::max(body.radius, orb.radius * 1.15f);
    body.inverseMass  = 1.0f / (orb.radius * orb.radius); // True weights differ so much that piles get crushed

    if (isDirected(e))
    {
        // A plain ball, or its hair would make it stumble while rolling. Heavy enough to nudge others
        constexpr float WEIGHT = 3.0f; // Times that of other orbs its size
        body.parts        = nullptr;
        body.radius       = orb.radius;
        body.inverseMass /= WEIGHT;
    }

    orb.body = m_orbPhysics.add(body);

    if (flies)
    {
        // It was hovering, so let it come down where it is
        orb.trip = OrbTrip{};
        orb.trip.mood = OrbMood::Landing;
        orb.trip.goal = { t.pos.x, t.pos.z };
        m_orbPhysics.holdAttitude(orb.body, t.orientation(), true);
    }
}

OrbPhysics::Water::Surface Scene_IC_Camp::seaAt(float x, float z)
{
    const WaterSurface::Point point = m_waterSurface->surfaceAt({ x, z }, m_seaLevel - heightAt(x, z), m_seaLevel);
    return { m_seaLevel + point.height, point.normal, point.velocity };
}

void Scene_IC_Camp::removeOrbBody(int index)
{
    const std::vector<OrbBody>& bodies = m_orbPhysics.bodies();
    const auto tell = [&](int body) // Its owner, if that still exists
    {
        const SoAEntityHandle owner = bodies[index].owner;
        if (m_entityManager.hasOrb(owner)) m_entityManager.getOrb(owner).body = body;
    };

    tell(-1);
    m_orbPhysics.remove(index);
    if (index < static_cast<int>(bodies.size())) tell(index);
}

void Scene_IC_Camp::updateOrbPhysics(float dt)
{
    const sf::Clock clock;
    const auto& player = m_entityManager.getTransform(m_player);
    std::vector<OrbBody>& bodies = m_orbPhysics.bodies();

    // Orbs are let go a little further out than they join, so none keeps switching at the edge
    constexpr double LEAVE_RANGE = ORB_PHYSICS_RANGE * 1.1;
    for (int i = static_cast<int>(bodies.size()) - 1; i >= 0; --i)
    {
        if (isDirected(bodies[i].owner)) continue; // The player is wherever it is
        const bool exists = m_entityManager.hasOrb(bodies[i].owner); // The debug overlay can destroy orbs
        const glm::dvec2 offset(bodies[i].position.x - player.pos.x, bodies[i].position.z - player.pos.z);
        if (exists && glm::dot(offset, offset) < LEAVE_RANGE * LEAVE_RANGE) continue;

        removeOrbBody(i);
    }

    const OrbPhysics::GroundQuery ground = [this](float x, float z) -> OrbPhysics::Ground
    {
        return { heightAt(x, z), toGLMVec3(normalAt(x, z)) };
    };
    m_orbPhysics.platform = [this](const glm::vec3& centre) -> std::optional<OrbPhysics::Ground>
    {
        const auto deck = deckBelow(centre);
        if (!deck) return std::nullopt;
        return OrbPhysics::Ground{ deck->height, deck->normal };
    };
    // An orb on a bridge plans its way along it
    float from = 0.0f;
    const OrbPhysics::GroundQuery floor = [&](float x, float z) -> OrbPhysics::Ground
    {
        return { floorAt(x, from, z), floorNormalAt(x, from, z) };
    };
    const OrbPhysics::Water water{
        .at = [this](float x, float z) { return seaAt(x, z); },
        .highest = m_seaLevel + m_waterSurface->highestWave() };
    const OrbBehaviour::World world{ floor, m_seaLevel, m_collision, water };
    for (int i = 0; i < static_cast<int>(bodies.size()); ++i)
    {
        if (isDirected(bodies[i].owner)) continue; // Does as it is told
        from = static_cast<float>(bodies[i].position.y);
        COrb& orb = m_entityManager.getOrb(bodies[i].owner);
        const auto& movements = bodies[i].parts == &m_orbParts ? m_orbMovements : m_orbFancyMovements;
        m_orbBehaviour.update(m_orbPhysics, i, orb, movements[orb.speciesIdx], world, dt);
    }

    m_orbPhysics.update(dt, ground, m_collision, playerAmongOrbs(), &water);

    for (int i = 0; i < static_cast<int>(bodies.size()); ++i)
    {
        const glm::dvec3 p = m_orbPhysics.drawPosition(i);
        auto& t = m_entityManager.getTransform(bodies[i].owner);
        t.pos = sf::Vector3f(float(p.x), float(p.y), float(p.z));

        // Only orbs that turned need their directions worked out again
        const glm::quat turned = m_orbPhysics.drawOrientation(i);
        if (turned != t.orientation()) t.setOrientation(turned);
    }

    m_orbPhysicsMs = std::lerp(m_orbPhysicsMs, clock.getElapsedTime().asMicroseconds() / 1000.0f, 0.05f);
}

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

    for (const OrbPhysics::Splash& splash : m_orbPhysics.splashes())
    {
        if (!isNear(splash.place)) continue;
        m_splashes->splash(splash.place, splash.radius, splash.speed);
        m_seaSounds->splash(splash.place, splash.radius, splash.speed);
    }

    for (OrbBody& body : m_orbPhysics.bodies())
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

void Scene_IC_Camp::loadOrbMovement()
{
    OrbMovements loaded;
    if (!m_orbMovementPath.empty()) loaded = loadOrbMovements(m_orbMovementPath);

    const auto take = [&](const std::string& name)
    {
        const auto it = loaded.find(name);
        if (it == loaded.end())
        {
            std::cerr << "No orb movement for " << name << "; using the defaults" << std::endl;
            return OrbMovement{};
        }
        const OrbMovement movement = it->second;
        loaded.erase(it);
        return movement;
    };

    const Assets& assets = Assets::Instance();
    m_orbMovements.clear();
    m_orbFancyMovements.clear();
    for (int i = 0; i < SPECIES_COUNT; ++i) m_orbMovements.push_back(take(assets.getSpeciesName(i)));
    for (int i = 0; i < assets.getOrbFancyUBO().count(); ++i)
    {
        m_orbFancyMovements.push_back(take(assets.getOrbFancyName(i)));
    }
    for (const auto& [name, movement] : loaded)
        std::cerr << m_orbMovementPath << ": there is no orb called " << name << std::endl;
}

void Scene_IC_Camp::callOrbs(float distance)
{
    const sf::Vector3f& pos = m_entityManager.getTransform(m_player).pos;
    for (int i = 0; i < static_cast<int>(m_orbPhysics.bodies().size()); ++i)
    {
        const OrbBody& body = m_orbPhysics.bodies()[i];
        if (glm::distance(body.position, glm::dvec3(pos.x, pos.y, pos.z)) > distance) continue;

        constexpr float ROOM = 2.5f; // Metres to leave around the player
        COrb& orb = m_entityManager.getOrb(body.owner);
        const bool flies = body.parts != &m_orbParts && m_orbFancyMovements[orb.speciesIdx].flight != OrbFlight::None;
        if (flies)
        {
            // Beside the player rather than on top, on the side it comes from
            const glm::vec2 from = Heading::flat(body.position) - glm::vec2(pos.x, pos.z);
            const float     away = std::max(glm::length(from), 0.1f);
            OrbBehaviour::setFlightGoal(m_orbPhysics, i, orb, glm::vec2(pos.x, pos.z) + from / away * (ROOM * 2.0f));
        }
        else OrbBehaviour::setGoal(orb, { pos.x, pos.z }, ROOM + body.radius);
        orb.trip.called = true;
    }
}

void Scene_IC_Camp::dropOrbs(int count)
{
    constexpr float DISTANCE = 15.0f; // Metres in front of the player
    constexpr float SPREAD   = 5.0f;

    static std::mt19937 rng(2024);
    std::uniform_real_distribution<float> offset(-SPREAD, SPREAD), radiusDist(0.2f, 1.2f);
    std::uniform_real_distribution<float> yaw(0.0f, 360.0f), gaze(-0.7f, 0.7f);
    std::uniform_int_distribution<int>    species(0, SPECIES_COUNT - 1);

    const auto& player = m_entityManager.getTransform(m_player);
    const glm::vec3 forward = player.orientation() * glm::vec3(0.0f, 0.0f, -1.0f);
    const glm::vec2 ahead   = glm::normalize(glm::vec2(forward.x, forward.z)) * DISTANCE;

    for (int i = 0; i < count; ++i)
    {
        const float x = player.pos.x + ahead.x + offset(rng);
        const float z = player.pos.z + ahead.y + offset(rng);
        CTransform3D t(sf::Vector3f(x, heightAt(x, z) + 5.0f + i * 0.15f, z));
        t.setRotation(0.0f, yaw(rng), 0.0f);

        const COrb orb(radiusDist(rng));
        CEyes eyes;
        eyes.gazeDirection = { gaze(rng), gaze(rng) };
        const int look = species(rng);

        m_entityManager.queueSpawn("orb", [=](SoAEntityHandle e, EntityManager& em)
        {
            em.addTransform(e, t);
            em.addOrb(e, orb);
            em.addBob(e, CBob(0.5f, 0.1f, 0.0f));
            em.addEyes(e, eyes);
            em.getOrb(e).speciesIdx = look;
        });
    }
}

template<typename F>
void Scene_IC_Camp::forEachEyesWithin(float distance, F&& touch)
{
    const sf::Vector3f& player = m_entityManager.getTransform(m_player).pos;
    for (OrbBody& body : m_orbPhysics.bodies())
    {
        const glm::dvec3 offset = body.position - glm::dvec3(player.x, player.y, player.z);
        if (glm::dot(offset, offset) < distance * distance) touch(body, m_entityManager.getEyes(body.owner));
    }
}

glm::vec3 Scene_IC_Camp::playerFace()
{
    const float height = playerEyeHeight();
    return toGLMVec3(m_entityManager.getTransform(m_player).pos) + glm::vec3(0.0f, height, 0.0f);
}

void Scene_IC_Camp::updateOrbEyes(float dt)
{
    constexpr float WATCH_DISTANCE = 100.0f;
    constexpr float EYES_DISTANCE  = 300.0f; // Even the largest eyes are only a pixel or two from here
    static_assert(EYES_DISTANCE < ORB_PHYSICS_RANGE);

    if (m_orbsWatchPlayer)
    {
        const glm::vec3 face = playerFace();
        forEachEyesWithin(WATCH_DISTANCE, [&](const OrbBody&, CEyes& eyes) { EyeBehaviour::lookAt(eyes, face); });
    }

    // The same twilight as dayLightingFactor() in celestial.glsl
    const float sunHeight = glm::degrees(std::asin(glm::clamp(m_astroState.sunDirection.y, -1.0f, 1.0f)));
    const float daylight  = glm::smoothstep(-8.0f, 12.0f, sunHeight);

    constexpr float WALKING_SPEED = 0.5f;
    const sf::Vector3f& velocity = m_entityManager.getTransform(m_player).velocity;
    EyeReactions::World world{
        .playerFace  = playerFace(),
        .playerWalks = std::hypot(velocity.x, velocity.z) > WALKING_SPEED,
        .daylight    = daylight,
        .landings    = {} };

    for (const OrbPhysics::Landing& landing : m_orbPhysics.landings())
    {
        const OrbBody& body = m_orbPhysics.bodies()[landing.index];
        if (glm::distance(glm::vec3(body.position), world.playerFace) < EYES_DISTANCE)
            world.landings.push_back({ body.position, body.radius });
    }

    const sf::Vector3f& at = m_entityManager.getTransform(m_playsCharacter ? m_character : m_player).pos;
    const glm::dvec3    character(at.x, at.y, at.z);
    forEachEyesWithin(EYES_DISTANCE, [&](OrbBody& body, CEyes& eyes)
    {
        const auto& t   = m_entityManager.getTransform(body.owner);
        auto&       orb = m_entityManager.getOrb(body.owner);
        const bool  isPlayed = m_playsCharacter && body.owner == m_character;

        // Between the eyes. Creatures have them where orbCompound.glsl puts them
        glm::vec3 between(0.0f, 0.35f, -0.78f);
        if (body.parts != &m_orbParts)
        {
            const glm::vec4& eye = Assets::Instance().getOrbFancyShape(orb.speciesIdx).eyeCentreAndSpecies;
            between = { 0.0f, eye.z, -eye.x };
        }
        if (m_select && isDirected(body.owner))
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
        else if (isPlayed)
        {
            // Eyes on the way ahead, and wide open when it falls a long way
            constexpr float FALLING = 9.0f, DIZZY = 4.0f; // Metres and radians per second
            const glm::vec2 ahead = m_characterControl.heading() * 10.0f;
            if (glm::length(body.spin) < DIZZY)
                EyeBehaviour::lookAt(eyes, toGLMVec3(t.pos) + glm::vec3(ahead.x, 0.5f, ahead.y));
            else EyeBehaviour::lookAhead(eyes);
            EyeBehaviour::setMood(eyes, body.velocity.y < -FALLING ? EyeMood::Scared : EyeMood::Calm);
        }
        else
        {
            // They know very well who ran into them
            if (m_playsCharacter && body.startled && glm::distance(body.startledFrom, character) < CHARACTER_HEIGHT) body.shoved = true;
            if (m_orbsReact) m_eyeReactions.update(eyes, orb, body, world, dt);
            OrbBehaviour::followEyes(orb, body, eyes, dt);
        }
        const glm::quat orientation = t.orientation();
        m_eyeBehaviour.update(eyes, toGLMVec3(t.pos) + orientation * between * orb.radius, orientation, daylight, dt);
    });

    if (m_riding != Riding::No)
    {
        // The driver has no body among the orbs
        const auto& t    = m_entityManager.getTransform(m_character);
        const auto& orb  = m_entityManager.getOrb(m_character);
        auto&       eyes = m_entityManager.getEyes(m_character);
        const glm::vec4& eye    = Assets::Instance().getOrbFancyShape(orb.speciesIdx).eyeCentreAndSpecies;
        const glm::vec3  centre = toGLMVec3(t.pos);
        const glm::quat  orientation = t.orientation();
        EyeBehaviour::lookAt(eyes, centre + glm::vec3(m_lookingTo.x, std::tan(m_lookingUp), m_lookingTo.y) * 10.0f);
        EyeBehaviour::setMood(eyes, m_vehicles[m_ridden].vehicle->isInAir() ? EyeMood::Happy : EyeMood::Calm);
        m_eyeBehaviour.update(eyes, centre + orientation * glm::vec3(0.0f, eye.z, -eye.x) * orb.radius, orientation, daylight, dt);
    }

    // What nobody reacted to by now is old news
    for (OrbBody& body : m_orbPhysics.bodies()) body.startled = false;
}

void Scene_IC_Camp::addOrbCollider(SoAEntityHandle e, bool fancy)
{
    const auto& t   = m_entityManager.getTransform(e);
    const auto& orb = m_entityManager.getOrb(e);
    const glm::vec3 centre = toGLMVec3(t.pos);

    if (!fancy)
    {
        // Reaches the front of the eyes, as placed in orbCompound.glsl
        constexpr float WITH_EYES = 1.144f;
        m_collision.addMover({ centre, glm::mat3(orb.radius * WITH_EYES) });
        return;
    }

    const glm::mat3 toWorld = glm::mat3_cast(t.orientation()) * orb.radius;
    for (const OrbPart& part : m_orbFancyParts[orb.speciesIdx])
        m_collision.addMover({ centre + toWorld * part.centre, toWorld * part.semiAxes });
}

void Scene_IC_Camp::buildOrbParts()
{
    // As in orbCompound.glsl, on engine axes: x = right, y = up, -z = forward
    m_orbParts = {
        { glm::vec3(0.0f), glm::mat3(1.0f) },
        { {  0.35f, 0.35f, -0.78f }, glm::mat3(0.22f) },
        { { -0.35f, 0.35f, -0.78f }, glm::mat3(0.22f) },
    };

    // As in orbFancyCompound.glsl, whose axes are x = forward, y = left, z = up
    const glm::mat3 toEngine(glm::vec3(0.0f, 0.0f, -1.0f), glm::vec3(-1.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    const int characters = Assets::Instance().getOrbFancyUBO().count();
    m_orbFancyParts.clear();
    for (int i = 0; i < characters; ++i)
    {
        const OrbFancyShape& shape = Assets::Instance().getOrbFancyShape(i);
        const auto part = [&](const glm::vec3& at, const glm::mat3& rotation, const glm::vec3& scale) -> OrbPart
        {
            const glm::mat3 axes = toEngine * rotation;
            return { toEngine * at, { axes[0] * scale.x, axes[1] * scale.y, axes[2] * scale.z } };
        };

        const glm::mat3 unrotated(1.0f);
        const float c = std::cos(shape.partCentreAndPitch.w), s = std::sin(shape.partCentreAndPitch.w);
        const glm::mat3 pitch(c, 0.0f, -s,   0.0f, 1.0f, 0.0f,   s, 0.0f, c);
        const glm::vec3 eye(shape.eyeCentreAndSpecies);
        const glm::vec3 eyeScale(shape.bodyScaleAndEyeRadius.w);

        m_orbFancyParts.push_back({
            part(glm::vec3(0.0f), unrotated, glm::vec3(shape.bodyScaleAndEyeRadius)),
            part(glm::vec3(shape.partCentreAndPitch), pitch, glm::vec3(shape.partScale)),
            part(eye, unrotated, eyeScale),
            part({ eye.x, -eye.y, eye.z }, unrotated, eyeScale),
        });
    }
}

void Scene_IC_Camp::updateOrbBobbing(SoAEntityHandle e, float dt)
{
    const std::string& tag = m_entityManager.getTag(e);
    if (tag != "orb" && tag != "orbFancy") return;

    auto& t   = m_entityManager.getTransform(e);
    auto& bob = m_entityManager.getBob(e);
    auto& orb = m_entityManager.getOrb(e);

    updateBob(e, dt);

    const float bobbing = std::sin(bob.accumulator * 6.2831853f);
    const float bobbed  = floorAt(t.pos.x, t.pos.y, t.pos.z) + bob.magnitude * (1.0f + bobbing) + orb.radius + orb.hover;

    // Afloat, a bit over a third of it is under water
    const float afloat = m_seaLevel + orb.radius * (0.2f + 0.15f * bobbing);

    t.pos.y      = std::max(bobbed, afloat);
    t.velocity.y = 0.0f;
}

// =========================================================================
// Coordinate and Color Utilities
// =========================================================================

sf::Glsl::Vec3 Scene_IC_Camp::colorToShader(const sf::Color& color) 
{
    return sf::Glsl::Vec3(
        color.r / 255.0f,
        color.g / 255.0f,
        color.b / 255.0f
    );
}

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

void Scene_IC_Camp::sGUI()
{
    ImGui::Begin("Scene Properties##IC_Camp");

    ImGui::Text("FPS: %.1f", m_fps);

    if (ImGui::BeginTabBar("MyTabBar"))
    {
        if (ImGui::BeginTabItem("Debug"))
        {
            ImGui::Checkbox("Draw Grid", &m_drawGrid);
            ImGui::Checkbox("Draw Hex Grid", &m_drawHexGrid);
            ImGui::Checkbox("Draw Textures", &m_drawTextures);
            ImGui::Checkbox("Draw Debug", &m_drawCollision);
            ImGui::Checkbox("Draw Shadows", &m_debugShowShadowMap);
            ImGui::Checkbox("Show Cascade Colors", &m_debugShowCascadeColors);
            sf::Vector2i mousePos = m_cachedMousePos;
            sf::Vector2f mouseScreen(float(mousePos.x), float(mousePos.y));

            sf::Vector3f worldPos = screenToWorld(mousePos);
            sf::Vector2i hexCoords = WCH::worldToHex(worldPos.x, worldPos.z);

            auto& playerTransform = m_entityManager.getTransform(m_player);
            sf::Vector3f rel = m_homeLocation3D - playerTransform.pos;
            float dist = std::sqrt(rel.x*rel.x + rel.y*rel.y + rel.z*rel.z);

            ImGui::Text("Mouse screen: (%.1f, %.1f)", mouseScreen.x, mouseScreen.y);
            ImGui::Text("World pos: (%.1f, %.1f, %.1f)", worldPos.x, worldPos.y, worldPos.z);
            ImGui::Text("Hex coords: (%d, %d)", hexCoords.x, hexCoords.y);
            ImGui::Text("Distance: %.1f", dist);
            ImGui::Text("Camera Forward: (%.2f, %.2f, %.2f)", 
                m_entityManager.getTransform(m_camera).forward().x,
                m_entityManager.getTransform(m_camera).forward().y,
                m_entityManager.getTransform(m_camera).forward().z
            );
            ImGui::Text("Camera Right: (%.2f, %.2f, %.2f)", 
                m_entityManager.getTransform(m_camera).right().x,
                m_entityManager.getTransform(m_camera).right().y,
                m_entityManager.getTransform(m_camera).right().z
            );
            ImGui::Text("Camera Up: (%.2f, %.2f, %.2f)", 
                m_entityManager.getTransform(m_camera).up().x,
                m_entityManager.getTransform(m_camera).up().y,
                m_entityManager.getTransform(m_camera).up().z
            );
            if (ImGui::Button("Reset Orientation", ImVec2(-1.0f, 0.0f))) // -1.0f spans full width of panel
            {
                m_entityManager.getTransform(m_player).setRotation(0.0f, 0.0f, 0.0f);
            }
            ImGui::Separator();

            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Character"))
        {
            ImGui::TextUnformatted("V switches between the character and walking on foot");
            const int kinds = Assets::Instance().getOrbFancyUBO().count();
            for (int kind = 0; kind < kinds; ++kind)
            {
                if (m_orbFancyMovements[kind].flight != OrbFlight::None) continue; // Not to be played
                if (kind > 0) ImGui::SameLine();
                if (ImGui::Button(Assets::Instance().getOrbFancyName(kind).c_str())) becomeCharacter(kind);
            }

            // Changes last until the game is closed; the defaults are in CharacterControl.h
            CharacterControl::Settings& feel = m_characterControl.settings;
            ImGui::SliderFloat("Hop Speed", &feel.hopSpeed, 1.0f, 12.0f, "%.1f m/s");
            ImGui::SliderFloat("Hop Kick", &feel.hopKick, 0.5f, 6.0f, "%.1f m/s");
            ImGui::SliderFloat("Jump Kick", &feel.jumpKick, 2.0f, 12.0f, "%.1f m/s");
            ImGui::SliderFloat("Steering in the Air", &feel.airGrip, 0.0f, 40.0f, "%.0f m/s2");
            ImGui::SliderFloat("Roll Speed", &feel.rollSpeed, 2.0f, 25.0f, "%.1f m/s");
            ImGui::SliderFloat("Roll Push", &feel.rollPush, 1.0f, 25.0f, "%.0f m/s2");
            ImGui::SliderFloat("Swim Speed", &feel.swimSpeed, 0.5f, 8.0f, "%.1f m/s");

            ImGui::SeparatorText("Camera");
            for (int i = 0; i < static_cast<int>(m_followCamera.styles.size()); ++i)
            {
                if (i > 0) ImGui::SameLine();
                ImGui::RadioButton(m_followCamera.styles[i].name, &m_followCamera.style, i);
            }
            // Likewise, with the defaults in FollowCamera.h
            FollowCamera::Style& style = m_followCamera.styles[m_followCamera.style];
            ImGui::SliderFloat("Distance", &style.distance, 2.0f, 30.0f, "%.1f m");
            ImGui::SliderAngle("Tilt", &style.pitch, -75.0f, 0.0f);
            ImGui::SliderFloat("Turning", &style.swing, 0.0f, 4.0f, "%.1f rad/s");
            ImGui::SliderFloat("Zoom", &m_followCamera.scale, 0.125f, 2.5f, "x %.2f");
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("SSAO Debug"))
        {
            ImGui::Checkbox("Show SSAO Blur", &m_debugShowSSAOBlur);
            ImGui::SliderFloat("SSAO Kernel Radius", &m_debugSSAOKernelRadius, 0.1f, 100.0f);
            ImGui::SliderFloat("SSAO Bias", &m_debugSSAOBias, 0.0001f, 1.0f);
            ImGui::SliderInt("SSAO Sample Count", &m_sampleCount, 1, m_ssaoKernelSize);
            ImGui::Separator();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Orb Physics"))
        {
            ImGui::Text("Orbs taking part: %d", static_cast<int>(m_orbPhysics.bodies().size()));
            ImGui::Text("Awake: %d, contacts: %d", m_orbPhysics.awakeCount(), m_orbPhysics.contactCount());
            ImGui::Text("Time per frame: %.2f ms", m_orbPhysicsMs);
            ImGui::SliderFloat("Bounciness", &m_orbPhysics.settings.bounciness, 0.0f, 0.95f);
            ImGui::SliderFloat("Grip", &m_orbPhysics.settings.grip, 0.0f, 1.5f);
            ImGui::SliderFloat("Rolling drag", &m_orbPhysics.settings.rollDrag, 0.0f, 0.5f);
            if (ImGui::Button("Toss orbs within 60 m"))
            {
                const sf::Vector3f& pos = m_entityManager.getTransform(m_player).pos;
                m_orbPhysics.toss({ pos.x, pos.y, pos.z }, 60.0f, 10.0f);
            }
            if (ImGui::Button("Drop 200 orbs ahead")) dropOrbs(200);

            ImGui::Separator();
            int bouncing = 0, rolling = 0, flying = 0, swimming = 0;
            for (const OrbBody& body : m_orbPhysics.bodies())
            {
                const OrbMood mood = m_entityManager.getOrb(body.owner).trip.mood;
                bouncing += mood == OrbMood::Bouncing;
                rolling  += mood == OrbMood::Rolling;
                flying   += mood == OrbMood::Flying || mood == OrbMood::Landing;
                swimming += mood == OrbMood::Swimming;
            }
            ImGui::Text("On their way: %d bouncing, %d rolling, %d flying, %d swimming", bouncing, rolling, flying, swimming);
            if (ImGui::Button("Call orbs within 100 m")) callOrbs(100.0f);
            if (ImGui::Button("Reload movement settings")) loadOrbMovement();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Eyes"))
        {
            constexpr float DISTANCE = 100.0f;
            if (ImGui::Checkbox("React by themselves", &m_orbsReact)) m_orbsWatchPlayer = false;
            ImGui::TextDisabled("Anything below turns that off");

            if (ImGui::Checkbox("Orbs within 100 m watch me", &m_orbsWatchPlayer))
            {
                m_orbsReact = false;
                forEachEyesWithin(2.0f * ORB_PHYSICS_RANGE, [](const OrbBody&, CEyes& eyes) { EyeBehaviour::lookAhead(eyes); });
            }
            if (ImGui::Button("Look at where I am standing"))
            {
                m_orbsReact = m_orbsWatchPlayer = false;
                forEachEyesWithin(DISTANCE, [face = playerFace()](const OrbBody&, CEyes& eyes) { EyeBehaviour::lookAt(eyes, face); });
            }
            ImGui::SameLine();
            if (ImGui::Button("Look ahead"))
            {
                m_orbsReact = m_orbsWatchPlayer = false;
                forEachEyesWithin(2.0f * ORB_PHYSICS_RANGE, [](const OrbBody&, CEyes& eyes) { EyeBehaviour::lookAhead(eyes); });
            }

            ImGui::Separator();
            static int mood = 0;
            for (int i = 0; i < static_cast<int>(m_eyeBehaviour.expressions.size()); ++i)
            {
                if (i % 4 != 0) ImGui::SameLine();
                if (ImGui::RadioButton(m_eyeBehaviour.expressions[i].name, &mood, i))
                {
                    m_orbsReact = false;
                    forEachEyesWithin(DISTANCE, [](const OrbBody&, CEyes& eyes) { EyeBehaviour::setMood(eyes, static_cast<EyeMood>(mood)); });
                }
            }

            // Changes last until the game is closed; the defaults are in EyeBehaviour.cpp
            EyeExpression& expression = m_eyeBehaviour.expressions[mood];
            ImGui::SliderFloat("Upper lid", &expression.upperLid, -0.25f, 1.0f);
            ImGui::SliderFloat("Lower lid", &expression.lowerLid, 0.0f, 1.0f);
            ImGui::SliderFloat("Slant (degrees)", &expression.slant, -45.0f, 45.0f);
            ImGui::SliderFloat("Pupils", &expression.pupils, -1.0f, 1.0f);
            ImGui::SliderFloat("Blinking", &expression.blinking, 0.0f, 5.0f);
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Weather"))
        {
            ImGui::Checkbox("Changes by Itself", &m_weather.changesByItself);
            const std::string_view name = Weather::KINDS[m_weather.kind()].name;
            if (m_weather.isTurning())
                ImGui::Text("Turning into %s, done in %.0f s", name.data(), m_weather.remaining());
            else if (m_weather.changesByItself)
                ImGui::Text("%s, next change in %.0f s", name.data(), m_weather.remaining());
            else
                ImGui::Text("%s", name.data());
            ImGui::SliderFloat("Pace of Changes", &m_weather.pace, 0.2f, 20.0f, "%.1f", ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);

            constexpr float QUICKLY = 20.0f; // Seconds
            for (int i = 0; i < static_cast<int>(Weather::KINDS.size()); ++i)
            {
                if (i % 3 != 0) ImGui::SameLine();
                if (ImGui::Button(Weather::KINDS[i].name)) m_weather.headFor(i, QUICKLY * m_weather.pace);
            }
            ImGui::Separator();
            ImGui::SliderFloat("Wind Speed", &m_windSpeed, 0.0f, 10.0f);
            float blowsTowards = glm::degrees(std::atan2(m_windDirection.x, -m_windDirection.y));
            if (blowsTowards < 0.0f) blowsTowards += 360.0f;
            if (ImGui::SliderFloat("Blows Towards (degrees)", &blowsTowards, 0.0f, 359.0f, "%.0f"))
            {
                const float angle = glm::radians(blowsTowards);
                m_windDirection = { std::sin(angle), -std::cos(angle) };
            }
            ImGui::SliderFloat("Cloud Cover", &m_cloudCover, 0.0f, 1.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SliderFloat("Sea Sounds", &m_seaSounds->volume, 0.0f, 2.0f, "%.2f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::Separator();
            ImGui::EndTabItem();
        }

        if (ImGui::BeginTabItem("Entity Manager"))
        {
            auto& m_entities = m_entityManager;
            static std::vector<std::string> tags;
            if (tags.size() != m_entities.getEntityMap().size() + 1)
            {
                tags.clear();
                tags.push_back("ALL");
                for (auto& [tag, entities] : m_entities.getEntityMap())
                {
                    tags.push_back(tag);
                }
            }
            static int currentTagIndex = 0;
            static int currentEntityIndex = 0;

            const char* currentTag = tags[currentTagIndex].c_str();
            if (ImGui::BeginCombo("Tags", currentTag))
            {
                for (int n = 0; n < tags.size(); n++)
                {
                    bool isSelected = (currentTagIndex == n);
                    if (ImGui::Selectable(tags[n].c_str(), isSelected))
                    {
                        currentTagIndex = n;
                        currentEntityIndex = 0;
                    }
                    if (isSelected)
                        ImGui::SetItemDefaultFocus();
                }
                ImGui::EndCombo();
            }
            std::vector<SoAEntityHandle> entities;
            if (tags[currentTagIndex] == "ALL") entities = m_entityManager.getEntities();
            else entities = m_entityManager.getEntities(tags[currentTagIndex]);
            if (!entities.empty())
            {
                std::vector<std::string> entityLabels;
                for (auto e : entities)
                {
                    entityLabels.push_back(m_entityManager.getTag(e) + " " + std::to_string(int(e.index)) + " " + std::to_string(int(1)) + "," + std::to_string(int(0)));
                }
                const char* currentEntity = entityLabels[currentEntityIndex].c_str();
                if (ImGui::BeginCombo("Entities", currentEntity))
                {
                    for (int n = 0; n < entityLabels.size(); n++)
                    {
                        bool isSelected = (currentEntityIndex == n);
                        if (ImGui::Selectable(entityLabels[n].c_str(), isSelected))
                            currentEntityIndex = n;
                        if (isSelected)
                            ImGui::SetItemDefaultFocus();
                    }
                    ImGui::EndCombo();
                }
                if (!entities.empty())
                {
                    auto entity = entities[currentEntityIndex];
                    ImGui::Text("ID: %d", int(entity.index));
                    ImGui::Text("Tag: %s", m_entityManager.getTag(entity).c_str());
                    ImGui::Button("Destroy Entity");
                    if (ImGui::IsItemClicked())
                    {
                        if (m_entityManager.getTag(entity) != "player")
                        {
                            m_entityManager.destroyEntity(entity);
                            currentEntityIndex = 0;
                        }
                    }
                }
            }
            ImGui::Separator();
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Time and Date"))
        {
            bool changed = false;
            float timeOfDayF = static_cast<float>(m_gameTimeOfDay);
            if (ImGui::SliderFloat("Time of Day (hours)", &timeOfDayF, 0.0f, 24.0f))
            {
                m_gameTimeOfDay = static_cast<double>(timeOfDayF);
                changed = true;
            }
            changed |= ImGui::SliderFloat("Latitude", &m_latitude, -90.0f, 90.0f);
            changed |= ImGui::SliderFloat("Longitude", &m_longitude, -180.0f, 180.0f);
            changed |= ImGui::InputInt("Year", &m_gameYear);
            changed |= ImGui::SliderInt("Month", &m_gameMonth, 1, 12, "%d", ImGuiSliderFlags_AlwaysClamp);
            const int daysInMonth = Astro::daysInMonth(m_gameMonth, m_gameYear);
            changed |= ImGui::SliderInt("Day", &m_gameDayOfMonth, 1, daysInMonth, "%d", ImGuiSliderFlags_AlwaysClamp);
            m_gameDayOfMonth = std::min(m_gameDayOfMonth, daysInMonth);

            // Eclipse tables give universal time
            const double universalTime = std::fmod(m_gameTimeOfDay - m_longitude / 15.0 + 48.0, 24.0);
            const int    minutes       = static_cast<int>(universalTime * 60.0);
            ImGui::Text("Universal time: %02d:%02d", minutes / 60, minutes % 60);
            ImGui::Text("Sun uncovered: %.1f%%", m_astroState.eclipse.sunVisible * 100.0f);
            if (changed) {
                updateAstronomySystem();
                updateShadowSun();
            }
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
    ImGui::End();
}