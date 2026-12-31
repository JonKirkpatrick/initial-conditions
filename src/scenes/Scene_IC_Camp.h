/**
 * @file Scene_IC_Camp.h
 * @brief The camp: the open world, and everything in it.
 *
 * It loads a level, passes on the input, and says in which order everything moves and is drawn. What is moved and drawn is
 * up to classes of their own, which it holds. New things belong in such a class too.
 */

#pragma once
#include <GL/glew.h>
#include "audio/SeaSounds.h"
#include "core/Assets.h"
#include "core/Bindings.h"
#include "ecs/SoAEntityManager.hpp"
#include "environment/Astro.hpp"
#include "environment/CollisionWorld.h"
#include "environment/Land.h"
#include "environment/OrbPhysics.h"
#include "environment/Plants.h"
#include "environment/Topography.h"
#include "environment/Weather.h"
#include "renderer/AmbientOcclusion.h"
#include "renderer/Clouds.h"
#include "renderer/GBuffer.h"
#include "renderer/LightingPass.h"
#include "renderer/Minimap.h"
#include "renderer/OceanPass.h"
#include "renderer/OrbPass.h"
#include "renderer/ShadowMaps.h"
#include "renderer/SkyPass.h"
#include "renderer/Splashes.h"
#include "renderer/TerrainPass.h"
#include "renderer/WaterSurface.h"
#include "renderer/WildPlants.h"
#include "scenes/Animals.h"
#include "scenes/Figures.h"
#include "scenes/CharacterSelect.h"
#include "scenes/CritterStudio.h"
#include "scenes/Gates.h"
#include "scenes/OnFoot.h"
#include "scenes/Orbs.h"
#include "scenes/Overlay.h"
#include "scenes/PlacedProps.h"
#include "scenes/Ribbons.h"
#include "scenes/PlayedCharacter.h"
#include "scenes/Ride.h"
#include "scenes/Scene.h"
#include "scenes/Vehicles.h"
#include "ui/HUD.h"
#include "ui/PhotoCamera.h"
#include <SFML/Graphics.hpp>
#include <SFML/System.hpp>
#include <cstdint>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>

class TerrainStreamer;

/**
 * @brief Holds the parts of the world and runs them, frame by frame.
 */
class Scene_IC_Camp : public Scene {

    // =========================================================================
    // Inner Types
    // =========================================================================

    /**
     * @brief Camera projection and viewport configuration parameters.
     */
    struct CameraConfig
    {
        unsigned int VIEWPORT_WIDTH;  ///< Viewport pixel width.
        unsigned int VIEWPORT_HEIGHT; ///< Viewport pixel height.
        float FOVY;                   ///< Vertical field of view in degrees.
        float NEAR_PLANE;             ///< Near clipping plane distance.
        float FAR_PLANE;              ///< Far clipping plane distance.
    };

    /**
     * @brief Control mode for player headlamp illumination.
     */
    enum class HeadlightState { Off, On, Auto };

protected:

    // =========================================================================
    // Core Scene State
    // =========================================================================

    std::string         m_levelPath;                                ///< Directory path to level assets and configuration.
    SoAEntityHandle     m_camera;                                   ///< ECS entity handle for active camera.
    SoAEntityHandle     m_player;                                   ///< ECS entity handle for player character.
    CameraConfig        m_cameraConfig;                             ///< Projection settings for primary view camera.
    OnFoot::PlayerConfig m_playerConfig;                            ///< Kinematic and collision settings for player.
    std::unique_ptr<TerrainStreamer> m_terrainStreamer;             ///< Asynchronous terrain streaming subsystem manager.
    sf::Vector2i        m_cachedMousePos{0,0};                     ///< Last recorded screen mouse position in pixels.
    bool                m_leftMousePressed                          = false; ///< Mouse button state flag.

    float               m_hexSize                                   = 1.f;   ///< Tactical hex grid cell radius scale.
    sf::Color           m_gridColour;                               ///< Render color for hex grid overlay lines.
    sf::Vector2f        m_homeLocationXZ{0.f, 0.f};                 ///< 2D home base spawn point in world space.
    sf::Vector3f        m_homeLocation3D{0.f, 0.f, 0.f};              ///< 3D home base spawn point in world space.

    // =========================================================================
    // Time, Date and Location
    // =========================================================================

    int                 m_gameYear                                  = 2000;  ///< In-game calendar year.
    int                 m_gameMonth                                 = 1;     ///< In-game calendar month [1-12].
    int                 m_gameDayOfMonth                            = 1;     ///< In-game calendar day of month [1-31].
    double              m_gameTimeOfDay                             = 12.0;  ///< In-game diurnal time in decimal hours [0.0 - 24.0).
    float               m_latitude                                  = 0.f;   ///< Geographic latitude in degrees.
    float               m_longitude                                 = 0.f;  ///< Geographic longitude in degrees.
    Astro::State        m_astroState;                               ///< Calculated celestial positions (Sun, Moon, Star matrix).
    glm::vec3           m_shadowSunDirection{0.f, 1.f, 0.f};        ///< Sun direction the shadows use. It moves in steps, as shadow edges shimmer while it changes.
    int                 m_shadowSunMinute                           = -1;    ///< In-game minute of the day that direction is from.

    // =========================================================================
    // Terrain
    // =========================================================================

    sf::Vector2f        m_topdownWorldMin{0.f, 0.f};                 ///< Minimum top-down world boundary corner.
    sf::Vector2f        m_topdownWorldSize{1.f, 1.f};                ///< Size dimensions of top-down world area.

    // =========================================================================
    // Ocean
    // =========================================================================

    float               m_seaLevel                                  = 0.0f;     ///< Height of the sea without waves. Heights of the land are measured from it.

    // =========================================================================
    // Wind
    // =========================================================================

    sf::Vector2f        m_windDirection{1.f, 0.f};                 ///< Normalized 2D world space wind direction.
    float               m_windSpeed                                 = 2.0f;     ///< World wind speed magnitude.

    // =========================================================================
    // Clouds
    // =========================================================================

    float                   m_cloudCover                            = 0.4f;     ///< Share of the sky that clouds fill [0, 1].
    Weather                 m_weather{ std::random_device{}() };                ///< Changes the wind and the clouds.
    std::unique_ptr<Clouds> m_clouds;                                           ///< Draws them and their shadow.

    // =========================================================================
    // Rendering — OpenGL Programs
    // =========================================================================

    GLuint              m_blitProgram           = Assets::Instance().getGLProgram("Blit");          ///< Shader program for full-screen texture blitting.
    GLuint              m_meshProgram           = Assets::Instance().getGLProgram("Mesh");          ///< Shader program for instanced models.
    GLuint              m_glassProgram          = Assets::Instance().getGLProgram("Glass");         ///< Shader program for the glass of vehicles.
    GLuint              m_meshShadowProgram     = Assets::Instance().getGLProgram("MeshShadow");    ///< Shader program for model shadow depth render.

    // =========================================================================
    // Rendering — Sea, Land and Buffers
    // =========================================================================

    std::unique_ptr<SeaSounds>    m_seaSounds;                          ///< Surf, splashes and swimming.
    std::unique_ptr<Splashes>     m_splashes;                           ///< Rings and drops where orbs hit or stir the sea.
    std::unique_ptr<WaterSurface> m_waterSurface;                       ///< Ripples of the sea, and the sky it reflects.

    std::unique_ptr<TerrainPass>  m_terrainPass;
    std::unique_ptr<OceanPass>    m_oceanPass;

    GLuint              m_fullscreenVAO                             = 0;    ///< Empty vertex array for full-screen passes that need no vertex data.

    // G-Buffer for deferred lighting
    std::unique_ptr<GBuffer> m_gBuffer;

    std::unique_ptr<AmbientOcclusion> m_ambientOcclusion;           ///< Darkens corners and creases.

    // Uniform Buffer Objects (UBOs) for camera and lighting data
    GLuint              m_cameraUBO                                 = 0;    ///< UBO handle for `CameraBlock` memory.
    GLuint              m_envUBO                                    = 0;    ///< UBO handle for `EnvironmentBlock` memory.
    GLuint              m_atmoUBO                                   = 0;    ///< UBO handle for `AtmosphereBlock` memory.

    // =========================================================================
    // Rendering — Blit
    // =========================================================================

    GLuint              m_blitVAO                                   = 0;    ///< Full-screen quad vertex array object.
    GLuint              m_blitVBO                                   = 0;    ///< Full-screen quad vertex buffer object.

    // =========================================================================
    // Rendering — Light, Sky and Minimap
    // =========================================================================

    std::unique_ptr<LightingPass> m_lightingPass;
    std::unique_ptr<SkyPass>      m_skyPass;
    std::unique_ptr<Minimap>      m_minimap;
    bool                          m_isMapLarge = false;
    glm::vec2                     m_mapAhead{ 0.0f, -1.0f }; ///< The way that is up on the map: where the player looks.

    // =========================================================================
    // Rendering — Shadow Map
    // =========================================================================

    std::unique_ptr<ShadowMaps> m_shadowMaps;

    // =========================================================================
    // Rendering — Sun and Atmosphere
    // =========================================================================

    float               m_sunIntensity          = 1.0f;  ///< Sun lighting intensity multiplier.

    // =========================================================================
    // Rendering — Orbs
    // =========================================================================

    std::unique_ptr<OrbPass> m_orbPass;

    // =========================================================================
    // Props, Plants, Orbs and the Land They Stand On
    // =========================================================================

    PlantKinds             m_plantKinds; ///< By the names of their models.
    CoverKinds             m_coverKinds = loadCoverKinds("./cover.json"); ///< What covers the land, and what that does to it.
    Gusts                  m_gusts;
    std::optional<std::uint32_t> m_plantSeed;  ///< Named by the level if its land plants itself.
    std::unique_ptr<WildPlants>  m_wildPlants;
    std::size_t                  m_propsKeptClear = 0; ///< How many placed props the wild plants leave room for.
    std::string            m_propsPath;  ///< Prop placement file named by the level, or empty.
    std::string            m_fencesPath; ///< Fence file named by the level, or empty.

    std::unique_ptr<PlacedProps> m_placedProps;
    std::unique_ptr<Ribbons>     m_ribbons;
    std::unique_ptr<Gates>       m_gates;
    std::unique_ptr<Orbs>        m_orbs;
    std::unique_ptr<Animals>     m_animals;
    std::unique_ptr<Figures>     m_figures;   ///< Bodies of the characters that have arms and legs.
    std::string                  m_critterSettings; ///< Named by the level if the player can make critters there, or empty.
    std::unique_ptr<CritterStudio> m_studio;
    std::vector<std::pair<std::string, int>> m_animalsAround; ///< Kinds and how many of each live around the start, from the level.
    std::unique_ptr<Land>  m_land;       ///< How high the ground, the bridges and the sea are.
    CollisionWorld         m_collision;  ///< Shapes of every placed prop, and of the orbs near the player.

    // =========================================================================
    // Rendering — HUD
    // =========================================================================

    std::unique_ptr<HUD> m_hud;     ///< User interface head-up display manager pointer.
    HUD_Data             m_hudData; ///< UI view model data binding container.

    // =========================================================================
    // Playable Character
    // =========================================================================

    int              m_wanderingFancies = 0;     ///< Number of orb fancies that roam the land, from the level.

    std::unique_ptr<PlayedCharacter> m_played;
    float            m_startFacing = 0.0f;        ///< Degrees clockwise from north, from the level.
    bool             m_startsAsCharacter = false; ///< Named by the level.
    std::unique_ptr<CharacterSelect> m_select;    ///< Only while the player picks a character.
    float            m_curtain = 0.0f;            ///< 1 = the picture is black, 0 = in full sight.

    // =========================================================================
    // Vehicles
    // =========================================================================

    std::unique_ptr<Vehicles> m_vehicles;
    std::unique_ptr<Ride>     m_ride;

    // =========================================================================
    // The Player on Foot
    // =========================================================================

    std::unique_ptr<OnFoot> m_onFoot;
    float                  m_playerStirred = 0.0f; ///< Metres the player moved through the water since their last ring on it.

    HeadlightState m_headlightState = HeadlightState::Auto; ///< Selected headlight activation behavior state.

    // =========================================================================
    // Debug and Editor Flags
    // =========================================================================

    std::unique_ptr<Overlay> m_overlay;
    PhotoCamera m_photos;                       ///< Saves pictures to show where something is.
    bool m_showGUI                  = false;    ///< Toggle rendering of ImGui diagnostic overlay windows.
    bool m_wasRiding                = false;    ///< In a vehicle, in the last frame.
    bool m_cursorMode               = false;    ///< Toggle active mouse picking cursor vs locked camera look.
    glm::vec3 m_nightAmbientFloor   = glm::vec3(0.002f, 0.003f, 0.006f); ///< RGB floor color for ambient night lighting.

    // =========================================================================
    // Performance Tracking
    // =========================================================================

    sf::Clock m_fpsClock;            ///< High-precision timer clock for measuring frame rate.
    int   m_fpsFrameCount           = 0;///< Frame accumulator counter.
    float m_fps                     = 0.0f;///< Evaluated frames-per-second metric.
    float m_lastFrameTime           = 0.0f;///< Delta time duration of previous frame in seconds.

    // =========================================================================
    // Scene Initialization
    // =========================================================================

    /** @brief Loads level manifest and entity data from specified file path. */
    void loadLevel(const std::string& filename);
    
    /** @brief Instantiates player character entity in ECS world. */
    void spawnPlayer();

    /** @brief Hands a character over to the player, with the camera behind it. */
    void playAs(SoAEntityHandle character, int kind);

    /** @brief Whether an orb is moved by a player or by the character selection, rather than by itself. */
    bool isDirected(SoAEntityHandle e) const;

    /** @brief Lines the characters up to choose from, once the land has loaded. */
    void beginSelect();

    /** @brief Moves the characters to choose from, and starts the game when the player has picked one. */
    void updateSelect(float dt);

    /** @brief Keys and mouse while choosing. */
    void doSelectAction(const Action& action);

    /** @brief From the world to the screen, through the camera. */
    glm::mat4 cameraMatrix();

    /** @brief Puts the player's character where the player is, and follows it with the camera. */
    void becomeCharacter(int kind);

    /** @brief Takes the character away and lets the player walk on from there in first person. */
    void leaveCharacter();

    /** @brief Instantiates view camera entity in ECS world. */
    void spawnCamera();

    /** @brief Stands waiting props on the ground once the terrain under them has loaded, and makes their gates work. */
    void placeWaitingProps();

    /// Lets plants grow by themselves around the camera, if the level has a seed for them.
    void updateWildPlants();

    /// Opens or closes the gate the player is looking at. Returns `false` if none is within reach.
    bool useGate();

    /// Draws the glass of the vehicles over the finished picture and its depth.
    void renderGlass();

    /// Swings the gates that are on their way. One waits while something blocks it.
    void updateGates(float dt);

    /** @brief Constructs HUD layout components. */
    void buildHud();

    /** @brief Constructs Uniform Buffer Objects (UBOs) for camera and environment data blocks. */
    void initUBOs();

    /** @brief Initializes scene state configuration, time settings, and camera vectors. */
    void initSceneConfiguration();

    /** @brief Compiles, links, and validates all scene OpenGL shader pipelines. */
    void initGraphicsPipelines();

    /** @brief Initializes current level state parameters. */
    void initLevelState();

    /** @brief Cleans up and releases all scene OpenGL graphic resources. */
    void cleanUpGraphicsResources();

    // =========================================================================
    // Per-Frame Updates
    // =========================================================================

    /** @brief Updates camera position, rotation matrices, and bobbing offsets. */
    void updateCamera(float dt);

    /** @brief Refreshes HUD UI data bindings from active game state. */
    void updateHUDData();

    /** @brief Recalculates astronomical celestial positions and sky lighting vectors. */
    void updateAstronomySystem();

    /** @brief Points the shadows away from where the sun is now. Otherwise they follow once a minute. */
    void updateShadowSun();

    /** @brief Runs the orb physics and moves the orbs to match. */
    void updateOrbPhysics(float dt);

    /** @brief Leaves rings and drops where orbs near the camera hit the sea or move through it. */
    void updateSplashes(float dt);

    /** @brief Metres from the player's feet up to their eyes. */
    float playerEyeHeight() const;

    /** @brief True if the camera is below the surface of the sea, waves included. */
    bool isCameraUnderwater();

    /** @brief Lets the wind and the clouds change. */
    void updateWeather(float dt);

    /** @brief Tells the current program what common/underwater.glsl needs. */
    void lookUnderwater(bool isUnderwater) const;

    /** @brief What `lookUnderwater()` gives the shaders. */
    glm::vec4 underwaterEye(bool isUnderwater) const;

    /** @brief The lamp of the player or character, or the soft light while choosing one. */
    Lamp headlamp() const;

    /** @brief Lets the player hear the sea from where the camera is. */
    void updateSeaSounds(float dt);

    /** @brief Where to look to meet the player's eyes. */
    glm::vec3 playerFace();

    /** @brief Moves the eyes of the orbs near enough for it to show. */
    void updateOrbEyes(float dt);

    /** @brief Moves the animals, once the camera is where it will be for this frame. */
    void updateAnimals(float dt);

    /** @brief Poses the characters that have arms and legs, the way they are moved. */
    void updateFigures(float dt);

    /** @brief Brings in critters that are ready, and draws the panel to describe one. */
    void updateStudio();
    /** @brief 0 at night, 1 in full daylight. */
    float daylight() const;

    // =========================================================================
    // Movement and Physics
    // =========================================================================

    /** @brief Evaluates entity physics, movement vectors, and velocity updates. */
    void sMovement(float dt);

    /** @brief Turns the player's input into movement of their character. */
    void steerCharacter(float dt);

    /** @brief Where the player is, for what the buttons do there. */
    Bindings::Place place() const;

    /** @brief Lets go of buttons that do something else by now, and stops running once the player stands still. */
    void updateHeldButtons(float dt);

    /** @brief Plays on as the next character, in the same spot. */
    void playNextCharacter();

    /** @brief How far the view turns in this frame to the right and down, in pixels of the mouse. */
    sf::Vector2f looked(const CInput& input, float dt, bool flies = false) const;

    /** @brief The player as the orbs feel them. Out of reach while there is a character to bump into instead. */
    OrbPhysics::Player playerAmongOrbs();

    /** @brief The boats that the sea has to stay out of. */
    OceanPass::Cabins nearestCabins() const;

    /** @brief Evaluates environmental conditions to determine if player headlights should activate automatically. */
    bool shouldHeadlightsBeOn() const;

    /** @brief Whether it is dark enough for the headlamp to come on by itself, and for the colours of the night on the map. */
    bool isDark() const;

    // =========================================================================
    // Render Passes
    // =========================================================================

    /** @brief Draws everything but the land into one of the shadow maps. */
    void drawShadowCasters(int cascade);

    /** @brief Renders all static props into the G-Buffer. */
    void renderProps();

    /** @brief Blits final scene render target texture to default screen framebuffer. */
    void blitToScreen(GLuint tex);

    // =========================================================================
    // Terrain Query Helpers
    // =========================================================================

    /**
     * @brief Measures camera height distance above terrain surface.
     * @param cameraPos 3D camera location in world space.
     * @return Distance scalar in meters above ground level.
     */
    float getCameraHeightAboveGround(const sf::Vector3f& cameraPos) const;

    // What `Land` says, for the many who ask
    float heightAt(float x, float z) const { return m_land->heightAt(x, z); }
    sf::Vector3f normalAt(float x, float z) const { return m_land->normalAt(x, z); }
    float floorAt(float x, float from, float z) const { return m_land->floorAt(x, from, z); }
    OrbPhysics::Water::Surface seaAt(float x, float z) const { return m_land->seaAt(x, z); }

    // =========================================================================
    // Coordinate and Color Utilities
    // =========================================================================

    /**
     * @brief Unprojects screen mouse pixel location into 3D world space position.
     * @param mousePos 2D screen pixel location.
     * @return Reconstructed 3D world position vector.
     */
    sf::Vector3f   screenToWorld(sf::Vector2i mousePos) const;

public:

    // =========================================================================
    // Public Interface
    // =========================================================================

    /**
     * @brief Constructs `Scene_IC_Camp` instance.
     * @param game Reference to primary `GameEngine` host.
     * @param levelPath File path to level manifest file.
     */
    Scene_IC_Camp(GameEngine& game, const std::string& levelPath);

    /**
     * @brief Destructor releasing allocated graphics resources and scene state.
     */
    ~Scene_IC_Camp() override;

    /** @brief Draws the frame rate in the top-left corner, between Renderer2D begin() and end(). */
    void drawFpsCounter();

    /** @brief Main scene update tick handler called once per frame. */
    void update() override;

    /** @brief Handles user input actions dispatched by primary game loop. */
    void sDoAction(const Action& action) override;

    /** @brief Takes over the sticks and triggers of the controller. */
    void sPad(const PadState& pad) override;

    /** @brief What the player chose in the options, except while choosing a character. */
    std::string_view actionFor(const Input& input) const override;

    bool isTyping() const override;
    void onPause() override;
    void onResume() override;

    /** @brief Primary render invocation executing scene pipelines in order. */
    void sRender() override;

    /** @brief Lifecycle callback invoked when scene gains active focus. */
    void onEnter() override;

    /** @brief Lifecycle callback invoked when scene loses active focus. */
    void onExit() override;

    /** @brief Lifecycle callback invoked when scene terminates. */
    void onEnd() override;

    /**
     * @brief Gets pointer to HUD user interface controller.
     * @return Pointer to active `HUD` instance.
     */
    HUD* getHUD() const override;

    /**
     * @brief Constructs `Topography::TerrainContext` bound to active terrain streamer.
     * @return Populated `TerrainContext` structure.
     */
    Topography::TerrainContext getTerrainContext() const;
};