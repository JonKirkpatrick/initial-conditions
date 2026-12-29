/**
 * @file Scene_IC_Camp.h
 * @brief Main interactive campaign scene class ("IC Camp").
 * 
 * Implements a full 3D environment scene integrating terrain streaming, dynamic astronomical illumination, 
 * ocean mesh synthesis, multi-cascade shadow mapping (CSM), deferred G-Buffer rendering with SSAO, 
 * and entity-component-system (SoA) orb creature fauna streaming.
 */

#pragma once
#include <GL/glew.h>
#include "scenes/Scene.h"
#include "audio/SeaSounds.h"
#include "renderer/Clouds.h"
#include "renderer/FollowCamera.h"
#include "scenes/CharacterSelect.h"
#include "renderer/SeaPatches.h"
#include "renderer/Splashes.h"
#include "renderer/WaterSurface.h"
#include "renderer/Model.h"
#include "renderer/OrbInstanceBuffer.h"
#include "renderer/TerrainPatches.h"
#include "renderer/gl/RenderTypes.h"
#include "ui/HUD.h"
#include "environment/CharacterControl.h"
#include "environment/CollisionWorld.h"
#include "environment/OrbPhysics.h"
#include "environment/EyeBehaviour.h"
#include "environment/EyeReactions.h"
#include "environment/OrbBehaviour.h"
#include "environment/OrbMovement.h"
#include "environment/Plants.h"
#include "environment/PropPlacements.h"
#include "renderer/WildPlants.h"
#include "environment/Topography.h"
#include "environment/Bridge.h"
#include "environment/Buggy.h"
#include "environment/Walker.h"
#include "environment/Watercraft.h"
#include "environment/Biplane.h"
#include "environment/Weather.h"
#include "ecs/SoAEntityManager.hpp"
#include "environment/Astro.hpp"
#include <SFML/System.hpp>

class TerrainStreamer;

/**
 * @brief Interactive campaign campsite scene class managing physics, rendering pipelines, and UI.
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
     * @brief Player motion and initial spawn properties.
     */
    struct PlayerConfig
    {
        float MOVE_SPEED;     ///< Movement speed in units per second.
        float ROTATION_SPEED; ///< Turn/yaw rotation rate scalar.
        float HEIGHT_OFFSET;  ///< Vertical offset above ground surface.
        float EYE_OFFSET;     ///< Camera eye elevation relative to player root.
        int POSITION_X;       ///< Initial X grid coordinate for spawn.
        int POSITION_Z;       ///< Initial Z grid coordinate for spawn.
    };

    /**
     * @brief Control mode for player headlamp illumination.
     */
    enum class HeadlightState { Off, On, Auto };

    /**
     * @brief Screen-Space Ambient Occlusion (SSAO) framebuffer and texture handle container.
     */
    struct SSAOPipeline {
        GLuint fbo = 0;      ///< Framebuffer object handle for raw SSAO pass.
        GLuint blurFBO = 0;  ///< Framebuffer object handle for SSAO blur pass.
        GLuint colorTex = 0; ///< Half-size texture storing unblurred ambient occlusion and distance.
        GLuint blurTex = 0;  ///< 2D texture storing spatially blurred ambient occlusion values.
        GLuint noiseTex = 0; ///< 4x4 tiled noise texture storing random rotation vectors.

        /**
         * @brief Destroys and cleans up OpenGL resources allocated for the SSAO pipeline.
         */
        void destroy() {
            if (fbo)     glDeleteFramebuffers(1, &fbo);
            if (blurFBO) glDeleteFramebuffers(1, &blurFBO);
            if (colorTex) glDeleteTextures(1, &colorTex);
            if (blurTex)  glDeleteTextures(1, &blurTex);
            if (noiseTex) glDeleteTextures(1, &noiseTex);
            fbo = blurFBO = colorTex = blurTex = noiseTex = 0;
        }
    };

protected:

    // =========================================================================
    // Core Scene State
    // =========================================================================

    std::string         m_levelPath;                                ///< Directory path to level assets and configuration.
    SoAEntityHandle     m_camera;                                   ///< ECS entity handle for active camera.
    SoAEntityHandle     m_player;                                   ///< ECS entity handle for player character.
    CameraConfig        m_cameraConfig;                             ///< Projection settings for primary view camera.
    PlayerConfig        m_playerConfig;                             ///< Kinematic and collision settings for player.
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

    float               m_topdownMaxHeight                          = 1.f;       ///< Elevation scale normalization maximum.
    sf::Vector2f        m_topdownWorldMin{0.f, 0.f};                 ///< Minimum top-down world boundary corner.
    sf::Vector2f        m_topdownWorldSize{1.f, 1.f};                ///< Size dimensions of top-down world area.

    // =========================================================================
    // Ocean
    // =========================================================================

    float               m_seaLevel                                  = 4.5f;     ///< World height elevation defining sea level plane.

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

    GLuint              m_minimapProgram        = Assets::Instance().getGLProgram("MiniMap");       ///< Shader program for radar minimap.
    GLuint              m_skyProgram            = Assets::Instance().getGLProgram("Sky");           ///< Shader program for skybox/celestial dome.
    GLuint              m_ssao                  = Assets::Instance().getGLProgram("SSAO");          ///< Shader program for SSAO screen-space evaluation.
    GLuint              m_ssao_blur             = Assets::Instance().getGLProgram("SSAOBlur");      ///< Shader program for SSAO spatial bilateral blur.
    GLuint              m_terrainProgram        = Assets::Instance().getGLProgram("Terrain");       ///< Shader program for terrain surface.
    GLuint              m_OrbCreatureProgram    = Assets::Instance().getGLProgram("OrbCreature");   ///< Shader program for instanced orb creatures.
    GLuint              m_blitProgram           = Assets::Instance().getGLProgram("Blit");          ///< Shader program for full-screen texture blitting.
    GLuint              m_lightingProgram       = Assets::Instance().getGLProgram("Lighting");      ///< Shader program for deferred lighting accumulation.
    GLuint              m_terrainShadowProgram  = Assets::Instance().getGLProgram("TerrainShadow"); ///< Shader program for terrain shadow map depth render.
    GLuint              m_orbShadowProgram      = Assets::Instance().getGLProgram("OrbShadow");     ///< Shader program for orb creature shadow depth render.
    GLuint              m_orbFancyProgram       = Assets::Instance().getGLProgram("OrbFancy");      ///< Shader program for instanced orb fancy characters.
    GLuint              m_orbFancyShadowProgram = Assets::Instance().getGLProgram("OrbFancyShadow");///< Shader program for orb fancy shadow depth render.
    GLuint              m_meshProgram           = Assets::Instance().getGLProgram("Mesh");          ///< Shader program for instanced models.
    GLuint              m_glassProgram          = Assets::Instance().getGLProgram("Glass");         ///< Shader program for the glass of vehicles.
    GLuint              m_meshShadowProgram     = Assets::Instance().getGLProgram("MeshShadow");    ///< Shader program for model shadow depth render.
    GLuint              m_oceanProgram          = Assets::Instance().getGLProgram("Ocean");         ///< Shader program for dynamic ocean surface waves.
    GLuint              m_terrainDepthProgram   = Assets::Instance().getGLProgram("TerrainDepth");  ///< Shader program for terrain depth pre-pass.


    // =========================================================================
    // Rendering — Render Textures and OpenGL Resources
    // =========================================================================

    GLuint              m_minimapFBO                                = 0;    ///< Framebuffer for rendering the tactical minimap.
    GLuint              m_minimapTexture                            = 0;    ///< Colour texture backing the tactical minimap display.
    unsigned int        m_minimapTextureSize                        = 256;  ///< Resolution dimension for minimap texture.

    // ocean pipeline
    std::unique_ptr<SeaPatches>   m_seaPatches;                         ///< Mesh of the sea around the camera.
    std::unique_ptr<SeaSounds>    m_seaSounds;                          ///< Surf, splashes and swimming.
    std::unique_ptr<Splashes>     m_splashes;                           ///< Rings and drops where orbs hit or stir the sea.
    std::unique_ptr<WaterSurface> m_waterSurface;                       ///< Ripples of the sea, and the sky it reflects.

    // terrain pipeline
    std::unique_ptr<TerrainPatches> m_terrainPatches;                       ///< Terrain mesh, drawn as patches.
    GLuint              m_fullscreenVAO                             = 0;    ///< Empty vertex array for full-screen passes that need no vertex data.

    // sphere impostor pipeline
    GLuint              m_cubeVAO                                   = 0;    ///< Impostor cube vertex array object.
    GLuint              m_fancyVAO                                  = 0;    ///< Impostor cube vertex array object with orb fancy instances.
    GLuint              m_cubeVBO                                   = 0;    ///< Impostor cube vertex buffer object.
    GLuint              m_cubeEBO                                   = 0;    ///< Impostor cube index buffer object.

    // G-Buffer for deferred lighting
    GLuint              m_gBufferFBO                                = 0;    ///< Framebuffer handle for G-Buffer pass.
    GLuint              m_gAlbedoTex                                = 0;    ///< G-Buffer albedo & specular 2D render texture.
    GLuint              m_gNormalTex                                = 0;    ///< G-Buffer world normal 2D render texture.
    GLuint              m_gIndicesTex                               = 0;    ///< G-Buffer material ID / index 2D render texture.
    GLuint              m_gRetroTex                                 = 0;    ///< G-Buffer retro-reflective / custom payload texture.
    GLuint              m_gDepthTex                                 = 0;    ///< G-Buffer hardware depth attachment texture.

    unsigned int        m_gBufferWidth                              = 0;    ///< Active width dimension of G-Buffer attachments.
    unsigned int        m_gBufferHeight                             = 0;    ///< Active height dimension of G-Buffer attachments.

    // SSAO Textures and Framebuffers
    SSAOPipeline        m_ssaoPipeline;                             ///< Container holding SSAO textures and framebuffers.
    std::vector<sf::Glsl::Vec3> m_ssaoKernel;                       ///< Sample kernel hemisphere vectors for SSAO.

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
    // Rendering — Deferred Lighting
    // =========================================================================

    GLuint              m_lightingVAO                               = 0;    ///< Screen quad VAO for deferred lighting pass.
    GLuint              m_lightingVBO                               = 0;    ///< Screen quad VBO for deferred lighting pass.

    // =========================================================================
    // Rendering — Shadow Map
    // =========================================================================

    GLuint                  m_shadowFBO                             = 0;     ///< Shadow map depth generation framebuffer.
    GLuint                  m_shadowDepthTexArray                   = 0;     ///< 2D Texture Array (`GL_TEXTURE_2D_ARRAY`) for CSM cascade depth maps.
    unsigned int            m_shadowMapSize                         = 2048;  ///< Resolution dimension per cascade shadow slice.
    static constexpr int    NUM_CASCADES                            = 5;     ///< Total number of active shadow map cascades. Must match shadows.glsl.
    static constexpr int    FAR_CASCADE                             = NUM_CASCADES - 1; ///< Holds terrain only, and is kept from frame to frame.
    static constexpr int    NUM_FINE_SHADOW_CASCADES                = 2;     ///< Nearest cascades drawn with full-detail terrain, the rest at half. Raise if terrain shows false shadows up close.

    /// Metres from the camera to where each cascade ends. Closer ends give sharper shadows.
    static constexpr float  CASCADE_ENDS[NUM_CASCADES]              = { 14.0f, 42.0f, 130.0f, 400.0f, 4600.0f };

    glm::mat4               m_lightViewProjCascades[NUM_CASCADES]   = {};    ///< Light View-Projection matrices per shadow cascade, from positions relative to the camera.
    glm::dvec3              m_cascadeCentres[NUM_CASCADES]          = {};    ///< Middle of each cascade, on axes that point along the light.
    float                   m_texelWorldSize[NUM_CASCADES]          = {};    ///< Texel side length in world space per cascade.

    /** @brief What the far cascade was last drawn from. It is only drawn again when this changes. */
    struct FarShadowSource
    {
        glm::dvec3            centre{0.0};
        glm::vec3             sunDirection{0.0f};
        sf::Vector2f          gridOrigin;
        std::array<GLint, 81> loadedTiles{};

        bool operator==(const FarShadowSource&) const = default;
    };
    FarShadowSource         m_farShadowSource;

    bool                    m_debugShowShadowMap                    = false;///< Debug flag to display shadow map texture array on HUD.
    bool                    m_debugShowCascadeColors                = false;///< Debug flag tinting terrain fragments by cascade index.

    // =========================================================================
    // Rendering — Sky Cubemap
    // =========================================================================

    unsigned int        m_skyCubemapHandle      = 0;     ///< Handle to uploaded OpenGL sky cubemap texture.
    bool                m_skyCubemapReady       = false; ///< Availability flag for sky cubemap.

    // =========================================================================
    // Rendering — Sun and Atmosphere
    // =========================================================================

    float               m_sunIntensity          = 1.0f;  ///< Sun lighting intensity multiplier.
    float               m_atmosphereTint        = 0.0f;  ///< Atmospheric scattering tint scalar.

    // =========================================================================
    // Rendering — Moon
    // =========================================================================

    GLuint              m_moonTexture = 0;              ///< Moon surface diffuse texture.

    // =========================================================================
    // Rendering — Orbs
    // =========================================================================

    /**
     * @brief Builds contiguous array of `OrbData` structures from ECS entity components.
     * @return Vector of formatted `OrbData` structs ready for GPU streaming.
     */
    static constexpr std::size_t    MAX_ORB_CAPACITY = 256000;          ///< Maximum GPU capacity for orb creature instance buffer.
    OrbInstanceBuffer               m_orbInstances{MAX_ORB_CAPACITY};   ///< Per-instance vertex buffer for orbs.
    /// How many orbs from the start of an instance buffer can cast a shadow into each cascade.
    using CasterCounts = std::array<int, NUM_CASCADES>;
    CasterCounts                    m_orbCasters{};                     ///< For orb creatures.
    CasterCounts                    m_fancyCasters{};                   ///< For orb fancies.

    std::vector<OrbData>            m_orbStagingBuffer;                 ///< CPU staging vector for packing active orb instances.

    static constexpr std::size_t    MAX_FANCY_CAPACITY = 16384;             ///< Maximum GPU capacity for orb fancy instance buffer.
    OrbInstanceBuffer               m_fancyInstances{MAX_FANCY_CAPACITY};   ///< Per-instance vertex buffer for orb fancies.
    std::vector<OrbData>            m_fancyStagingBuffer;                   ///< CPU staging vector for packing active orb fancy instances.

    // =========================================================================
    // Rendering — Props
    // =========================================================================

    /** @brief Every copy of one kind of prop. */
    struct PropGroup
    {
        const Model*                model = nullptr;
        std::unique_ptr<ModelBatch> batch;
        std::vector<ModelInstance>  placed;  ///< Copies standing on the terrain.
        std::vector<PropPlacement>  waiting; ///< Copies whose terrain has not loaded yet, so their height is unknown.
        float                       bends = 0.0f; ///< See PlantKind.
    };

    PlantKinds             m_plantKinds; ///< By the names of their models.
    Gusts                  m_gusts;
    std::optional<std::uint32_t> m_plantSeed;  ///< Named by the level if its land plants itself.
    std::unique_ptr<WildPlants>  m_wildPlants;
    std::size_t                  m_propsKeptClear = 0; ///< How many placed props the wild plants leave room for.
    std::string            m_propsPath;  ///< Prop placement file named by the level, or empty.
    std::string            m_fencesPath; ///< Fence file named by the level, or empty.
    std::vector<BridgeLine> m_waitingBridges; ///< Their terrain has not loaded yet.
    std::vector<Bridge>     m_bridges;
    std::vector<PropGroup> m_propGroups; ///< One entry per kind of prop.

    /** @brief A gate that the player can open and close. */
    struct Gate
    {
        std::size_t group;     ///< In m_propGroups.
        std::size_t index;     ///< In that group's placed copies.
        std::vector<std::uint32_t> shapes; ///< In m_collision, one per collider of its model.
        glm::vec3   hinge;     ///< World position.
        float       length;    ///< Metres from the hinge to the far end.
        float       closedYaw; ///< Degrees, as in PropPlacement.
        float       angle;     ///< Degrees it is open: positive towards the back of the fence, negative towards the front.
        float       target;    ///< Angle it swings to.
        float       speed = 0.0f; ///< Degrees per second, always positive.
    };
    std::vector<Gate>      m_gates;
    CollisionWorld         m_collision;  ///< Shapes of every placed prop, and of the orbs near the player.
    OrbPhysics             m_orbPhysics; ///< Bouncing of the orbs within ORB_PHYSICS_RANGE.
    std::string            m_orbMovementPath;     ///< Orb movement file named by the level, or empty.
    std::vector<OrbMovement> m_orbMovements;      ///< By species.
    std::vector<OrbMovement> m_orbFancyMovements; ///< By character.
    OrbBehaviour           m_orbBehaviour; ///< What those orbs decide to do.
    EyeBehaviour           m_eyeBehaviour; ///< Blinking, looking and expressions.
    EyeReactions           m_eyeReactions; ///< What they look at, and in what mood.
    bool                   m_orbsReact = true;        ///< Lets m_eyeReactions decide. The overlay turns it off to try things out.
    bool                   m_orbsWatchPlayer = false; ///< Orbs near the player keep looking at them. Set in the overlay.
    float                  m_orbPhysicsMs = 0.0f; ///< Smoothed time it takes per frame.
    std::vector<OrbPart>   m_orbParts;   ///< True shape of every orb creature.
    std::vector<std::vector<OrbPart>> m_orbFancyParts; ///< True shape of each fancy character.
    static constexpr int   SPECIES_COUNT = 7; ///< Orb creature species, the first ones in species.json.
    static constexpr float ORB_PHYSICS_RANGE = 1000.0f; ///< Metres from the player. Orbs further off only bob.


    // =========================================================================
    // Rendering — HUD
    // =========================================================================

    std::unique_ptr<HUD> m_hud;     ///< User interface head-up display manager pointer.
    HUD_Data             m_hudData; ///< UI view model data binding container.

    // =========================================================================
    // Playable Character
    // =========================================================================

    int              m_wanderingFancies = 0;     ///< Number of orb fancies that roam the land, from the level.

    static constexpr float CHARACTER_HEIGHT = 1.0f; ///< Metres, hair or cap included.

    // While they play as a character, the player entity goes wherever the character does
    bool             m_playsCharacter = false; ///< Third person, as one of the orb fancies. Otherwise first person, on foot.
    int              m_characterKind  = 0;     ///< Which one, as its index in orb_fancy.json.
    SoAEntityHandle  m_character;              ///< Only while m_playsCharacter.
    CharacterControl m_characterControl;
    bool             m_startsAsCharacter = false; ///< Named by the level.
    std::unique_ptr<CharacterSelect> m_select;    ///< Only while the player picks a character.
    float            m_curtain = 0.0f;            ///< 1 = the picture is black, 0 = in full sight.
    bool             m_hopsLeft = false;          ///< Which of the two footstep sounds the last hop made.
    FollowCamera     m_followCamera;
    float            m_lampYaw   = 0.0f;          ///< Radians, counter-clockwise from north. Where the headlamp of the character points.
    float            m_lampSlope = 0.0f;          ///< Metres it rises per metre, to follow the ground.

    // =========================================================================
    // Vehicles
    // =========================================================================

    /** @brief One vehicle in the world. */
    struct ParkedVehicle
    {
        std::unique_ptr<Vehicle>    vehicle;
        const Model*                model = nullptr;
        std::unique_ptr<ModelParts> parts; ///< Draws it.
        std::vector<std::uint32_t> shapes; ///< In m_collision, one per collider of its model.
        bool                       isSolid = false; ///< Those are where it stands. While it moves they are out of the way.
        std::vector<ModelInstance> places; ///< Of every object of the model, for drawing.
    };

    /** @brief Where a level wants a vehicle, until the land there has loaded. */
    struct VehiclePlacement
    {
        std::string kind; ///< "Walker", "Buggy", "Watercraft" or "Biplane", which are also the names of their models.
        glm::vec2 offset; ///< Metres east and south of the start.
        float     yaw;    ///< Degrees, counter-clockwise from north.
    };

    /** @brief How far the character is with getting in or out. */
    enum class Riding { No, Entering, Seated, Stopping, Leaving };

    std::vector<VehiclePlacement> m_waitingVehicles;
    std::vector<ParkedVehicle>    m_vehicles;
    int       m_ridden        = -1;                   ///< In m_vehicles, unless m_riding is No.
    Riding    m_riding        = Riding::No;
    float     m_hopped        = 0.0f;                 ///< Share of the hop into or out of the seat.
    glm::vec3 m_hopEnd{ 0.0f };                       ///< Where the character hops from, or to when it leaves.
    glm::quat m_hopFacing{ 1.0f, 0.0f, 0.0f, 0.0f };  ///< How it faced there.
    glm::vec2 m_lookingTo{ 0.0f, -1.0f };             ///< World X and Z the driver looks in. A walker turns there.
    float     m_lookingUp     = 0.0f;                 ///< Radians.
    float     m_sinceLooked   = 0.0f;                 ///< Seconds since they last looked around with the mouse.
    bool      m_fliesByHand   = false;                ///< With the stick of the controller, not to where one looks.
    float     m_handView      = 0.0f;                 ///< 0 to 1: how much the view from the cockpit goes along with that.
    glm::vec2 m_glance{ 0.0f };                       ///< Radians to the right and up that the pilot looks away from the nose.
    float     m_sinceGlance   = 10.0f;                ///< Seconds.
    glm::vec2 m_flightHeading{ 0.0f, -1.0f };         ///< Where it flies, as the camera sees it: a loop does not turn it round.
    float     m_upsideDown    = 0.0f;                 ///< Seconds that it has been.
    float     m_vehicleStirred = 0.0f;                ///< Metres it drove through the water since its last splash.
    float     m_cameraFlying  = 0.0f;                 ///< 0 to 1: how far the camera behind it looks along the flight.
    float     m_cameraUnder   = 0.0f;                 ///< 0 to 1: how far the camera behind it dives along.
    bool      m_splashesLeft  = false;                ///< Which side that was on.
    bool      m_fromCockpit   = true;                 ///< See through the driver's eyes, rather than from behind.
    glm::vec3 m_cockpitEye{ 0.0f };                   ///< Where the camera is in there.
    glm::quat m_cockpitView{ 1.0f, 0.0f, 0.0f, 0.0f };
    float     m_inCockpit     = 0.0f;                 ///< 0 = the camera is outside, 1 = in the cockpit.

    // =========================================================================
    // Player and Camera Feel
    // =========================================================================

    sf::Vector3f m_cameraBobOffset{0.f, 0.f, 0.f}; ///< Offset vector applied for camera view bobbing.
    float m_bobLag                  = 0.16f;  ///< Smoothing interpolation factor for camera bobbing $[0, 1]$.
    float m_crouchFactor            = 0.0f;   ///< Crouch interpolation state scalar $[0 = \text{standing}, 1 = \text{crouched}]$.
    float                  m_playerStirred = 0.0f; ///< Metres the player moved through the water since their last ring on it.
    bool                          m_isDiving      = false;              ///< The player swims below the surface.
    float                         m_diveFactor    = 0.0f;               ///< 0 upright, 1 stretched out in the water.
    bool                          m_eyesUnder     = false;              ///< Until they have come up all the way after a dive.
    float                         m_eyeLift       = 0.0f;               ///< Metres that waves hold them up by.

    HeadlightState m_headlightState = HeadlightState::Auto; ///< Selected headlight activation behavior state.

    // =========================================================================
    // Debug and Editor Flags
    // =========================================================================

    bool m_drawGrid                 = true;     ///< Toggle visibility of coordinate reference grid.
    bool m_drawHexGrid              = false;    ///< Toggle visibility of tactical hex cell grid lines.
    bool m_drawTextures             = true;     ///< Toggle surface texture sampling vs untextured debug shading.
    bool m_drawCollision            = false;    ///< Toggle rendering of entity collision boundaries.
    bool m_showGUI                  = false;    ///< Toggle rendering of ImGui diagnostic overlay windows.
    bool m_cursorMode               = false;    ///< Toggle active mouse picking cursor vs locked camera look.
    glm::vec3 m_nightAmbientFloor   = glm::vec3(0.002f, 0.003f, 0.006f); ///< RGB floor color for ambient night lighting.
    bool m_debugShowSSAO            = false;    ///< Debug flag to display unblurred SSAO texture on screen.
    bool m_debugShowSSAOBlur        = false;    ///< Debug flag to display blurred SSAO texture on screen.
    float m_debugSSAOKernelRadius   = 0.25f;    ///< World-space radius for SSAO sampling hemisphere.
    float m_debugSSAOBias           = 0.005f;   ///< Depth bias threshold offset preventing SSAO self-occlusion.
    int m_sampleCount               = 64;       ///< Number of kernel samples used in SSAO calculation.
    int m_ssaoKernelSize            = 64;       ///< Size of SSAO sample pattern array.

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

    /** @brief Adds a character of the usual size that stands on a point. It is up to a CharacterControl to move it. */
    SoAEntityHandle addCharacter(int kind, const sf::Vector3f& feet, glm::vec2 ahead);

    /** @brief Hands a character over to the player, with the camera behind it. */
    void playAs(SoAEntityHandle character, int kind);

    /** @brief Takes a character out of the world. */
    void removeCharacter(SoAEntityHandle character);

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

    /**
     * @brief Spawns an orb creature entity batch within specified hex coordinate bounds.
     * @param hexQ Axial Q hex coordinate center.
     * @param hexR Axial R hex coordinate center.
     * @param radius Dispersion radius around hex center.
     * @param bobRate Vertical bob oscillation frequency.
     * @param bobMagnitude Vertical bob oscillation magnitude.
     * @param eyes Eye component attributes for creature batch.
     * @param yaw Yaw rotation angle in degrees.
     * @param species Ocular species identifier mapping into `SpeciesUBO`.
     */
    void spawnOrbFauna(int hexQ, int hexR, float radius,
                      float bobRate = 2.0f, float bobMagnitude = 8.0f,
                      const CEyes& eyes = CEyes(), float yaw = 0.0f, int species = 0);

    /** @brief Spawns stress-test batch of debug orb entities. */
    void spawnDebugOrbs(int count);

    /**
     * @brief Spawns one orb fancy character.
     * @param hexQ Axial Q hex coordinate.
     * @param hexR Axial R hex coordinate.
     * @param character Index of the character in orb_fancy.json.
     * @param radius Orb radius in metres; every part scales with it.
     * @param bobRate Vertical bob oscillation frequency.
     * @param bobMagnitude Vertical bob oscillation magnitude.
     * @param eyes Eye component attributes.
     * @param yawRad Yaw rotation angle in radians.
     */
    void spawnOrbFancy(int hexQ, int hexR, int character, float radius,
                       float bobRate, float bobMagnitude, const CEyes& eyes, float yawRad);

    /** @brief Spawns every orb fancy character in a row facing the player, then scatters the rest nearby. */
    void spawnDebugFancy(int count);

    /** @brief Creates the props listed in the level's placement file. */
    void loadProps();

    /** @brief Stands waiting props on the ground once the terrain under them has loaded. */
    void placeWaitingProps();

    /// Lets plants grow by themselves around the camera, if the level has a seed for them.
    void updateWildPlants();

    /**
     * @brief How steeply a gate must tilt up to pass over the ground it points across.
     * @param hinge World position of its origin.
     * @param yaw Degrees, as in PropPlacement.
     * @return Metres up per metre along it. Zero where the ground is level or falls away.
     */
    float gateTilt(const Model& gate, const glm::vec3& hinge, float yaw) const;

    /// Opens or closes the gate the player is looking at. Returns `false` if none is within reach.
    bool useGate();

    /// Gets in or out of a vehicle. Returns `false` if there is nothing to get into.
    bool useVehicle();

    /// Puts a vehicle on clear, dry ground, or a boat on deep enough water, as near as possible to a place. Returns `false` if there is none.
    bool addVehicle(const std::string& kind, glm::vec2 place, glm::vec2 heading);

    /// Adds the vehicles of the level once the land has loaded.
    void placeWaitingVehicles();

    /// Moves the vehicles, and carries whoever rides one.
    void updateVehicles(float dt);

    /// Whether it flies too high to get out of.
    bool isHighUp(const Vehicle& vehicle);

    /// Turns the view of the driver along with a vehicle that is steered, by radians clockwise.
    void lookFromVehicle(const Vehicle& vehicle, float turned, float dt);

    /// Knocks away the orbs that a vehicle runs into. The heavy ones also stop the vehicle.
    void shoveOrbs(Vehicle& vehicle);

    /// Plays the engine of the ridden vehicle, if it has one.
    void hearEngine(const Vehicle& vehicle);

    /// Splashes and footsteps of a vehicle.
    void wetVehicle(const Vehicle& vehicle, float dt);

    /// Moves the character along with its vehicle, or through the air on its way in or out.
    void carryRider(float dt);

    /// A clear spot beside the ridden vehicle, as the centre of the character standing there.
    glm::vec3 spotBeside(const Vehicle& vehicle);

    /// Moves the camera into the cockpit, or back out. Call after updateFollowCamera().
    void updateCockpitCamera(float dt);

    /// Whether an orb sits in a vehicle, or is on its way in or out.
    bool isRider(SoAEntityHandle e) const { return m_riding != Riding::No && e == m_character; }

    /// Draws every vehicle with the current program.
    void drawVehicles() const;

    /// Draws the glass of the vehicles over the finished picture and its depth.
    void renderGlass();

    /// Swings the gates that are on their way. One waits while something blocks it.
    void updateGates(float dt);

    /// Puts a gate at an angle, turning at a speed in degrees per second towards larger angles.
    void turnGate(Gate& gate, float angle, float turning);

    /** @brief Constructs HUD layout components. */
    void buildHud();

    /** @brief Builds unit vertex cube geometry for sphere impostors. */
    void buildVertexCube();

    /** @brief Loads and uploads sky cubemap textures to OpenGL context. */
    void initializeSkyCubemap();

    /** @brief Initializes orb instance staging storage. */
    void initializeOrbShaderStorage();

    /** @brief Allocates G-Buffer render textures and framebuffer attachments. */
    void initializeGBuffer(unsigned int width, unsigned int height);

    /** @brief Creates 4x4 noise texture containing random rotation vectors for SSAO. */
    void initSSAONoiseTexture();

    /** @brief Generates hemispherical sample kernel array for SSAO pass. */
    void initSSAOKernel();

    /** @brief Allocates SSAO framebuffer objects and depth-stencil texture attachments. */
    void initSSAOFramebuffers();

    /** @brief Destroys and cleans up allocated G-Buffer textures and framebuffer. */
    void destroyGBuffer();

    /** @brief Allocates 2D Texture Array and framebuffer for Cascaded Shadow Mapping. */
    void initializeShadowMap(unsigned int size);

    /** @brief Releases shadow mapping textures and framebuffer handles. */
    void destroyShadowMap();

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

    /** @brief Uploads the moon image to a texture of exactly its own size. */
    void initMoonTexture();

    /** @brief Creates the framebuffer and texture the minimap is rendered into. */
    void initMinimapTarget();

    /** @brief Renders and updates minimap radar texture. */
    void updateMinimapTexture();

    /** @brief Recalculates astronomical celestial positions and sky lighting vectors. */
    void updateAstronomySystem();

    /** @brief Points the shadows away from where the sun is now. Otherwise they follow once a minute. */
    void updateShadowSun();

    /** @brief Updates movement head-bobbing animation offsets for entity. */
    void updateBob(SoAEntityHandle e, float dt, float horizSpeed);

    /** @brief Works out the shapes of the orbs, as the shaders draw them. */
    void buildOrbParts();

    /** @brief Reads how each kind of orb gets around. Can be called again to pick up changes. */
    void loadOrbMovement();

    /** @brief Sends every orb within a distance to where the player is now. */
    void callOrbs(float distance);

    /** @brief Takes an orb out of the simulation. Another may take over its index. */
    void removeOrbBody(int index);

    /** @brief Hands an orb over to the physics, from where it is now. */
    void startOrbPhysics(SoAEntityHandle e, bool fancy);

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
    void lookUnderwater(bool isUnderwater);

    /** @brief Lets the player hear the sea from where the camera is. */
    void updateSeaSounds(float dt);

    /** @brief The surface of the sea at a place, waves included. It carries on below the land. */
    OrbPhysics::Water::Surface seaAt(float x, float z);

    /** @brief Works out how deep the player stands in the water, and whether they swim. */
    void checkPlayerDepth();

    /** @brief Lets the player float on the waves and swim. */
    void swim(const sf::Vector3f& forward, float dt);

    /** @brief Drops new orb creatures in front of the player, to try out the physics. */
    void dropOrbs(int count);

    /** @brief Where to look to meet the player's eyes. */
    glm::vec3 playerFace();

    /** @brief Moves the eyes of the orbs near enough for it to show. */
    void updateOrbEyes(float dt);

    /** @brief Calls something with the eyes of every orb within a distance of the player. */
    template<typename F> void forEachEyesWithin(float distance, F&& touch);

    /** @brief Adds an orb creature or orb fancy to this frame's collisions. */
    void addOrbCollider(SoAEntityHandle e, bool fancy);

    /** @brief Updates vertical bobbing oscillation for orb fauna entity. */
    void updateOrbBobbing(SoAEntityHandle e, float dt);

    /** @brief Fits a shadow cascade around the camera's view, and works out its light matrix. */
    void fitCascade(int cascade);

    // =========================================================================
    // Movement and Physics
    // =========================================================================

    /** @brief Evaluates entity physics, movement vectors, and velocity updates. */
    void sMovement(float dt);

    /** @brief Processes player input vectors to handle movement and rotation. */
    void handlePlayerMovement(SoAEntityHandle player, float dt);

    /** @brief Turns the player's input into movement of their character. */
    void steerCharacter(float dt);

    /** @brief The aeroplane the player sits in, or nullptr. */
    const Vehicle* flownVehicle() const;

    /** @brief Whether the mouse or the controller flies it, and where the pilot looks besides that. */
    void steerFlight(float dt);

    /** @brief How far the view turns in this frame to the right and down, in pixels of the mouse. */
    sf::Vector2f looked(const CInput& input, float dt, bool flies = false) const;

    /** @brief Moves the player entity to where the physics left the character. */
    void followCharacter();

    /** @brief Points the camera at the character from behind. */
    void updateFollowCamera(float dt);

    /** @brief What the camera has to know about the character. */
    FollowCamera::Subject characterSubject();

    /** @brief The player as the orbs feel them. Out of reach while there is a character to bump into instead. */
    OrbPhysics::Player playerAmongOrbs();

    /** @brief Evaluates player gait state and triggers footstep audio events. */
    void sGaitAndFootsteps(float dt);

    /** @brief Resolves entity terrain collision and ground snapping. */
    void resolveEntityPosition(SoAEntityHandle e, float dt);

    /** @brief Evaluates environmental conditions to determine if player headlights should activate automatically. */
    bool shouldHeadlightsBeOn() const;

    // =========================================================================
    // Render Passes
    // =========================================================================

    /** @brief Renders depth maps for active CSM cascades into shadow texture array. */
    void runShadowPass();

    /** @brief Executes main terrain geometry deferred rendering pass into G-Buffer. */
    void runTerrainPass();

    /** @brief Renders instanced orb creatures using sphere impostor shader into G-Buffer. */
    void renderOrbCreature();

    /** @brief Renders instanced orb fancy characters into the G-Buffer. */
    void renderOrbFancy();

    /** @brief Renders all static props into the G-Buffer. */
    void renderProps();

    /** @brief Renders celestial skybox, star field, sun, and moon dome into the window. */
    void renderSky();

    /** @brief Executes Screen-Space Ambient Occlusion (SSAO) evaluation pass. */
    void runSSAOPass();

    /** @brief Executes spatial bilateral blur on computed SSAO buffer. */
    void runSSAOBlurPass();

    /** @brief Performs deferred lighting accumulation pass combining G-Buffer textures, shadows, and SSAO. */
    void deferredLighting();

    /** @brief Blits final scene render target texture to default screen framebuffer. */
    void blitToScreen(GLuint tex);

    /** @brief Draws the sky and clouds into the picture that the sea reflects. */
    void renderSkyMap();

    /** @brief Renders ocean mesh grid with procedural dynamic wave displacement. */
    void renderOceanGrid();

    // =========================================================================
    // Shader Uniform Upload
    // =========================================================================

    /** @brief Streams current frame active orb instance data into the GPU instance buffer. */
    void updateOrbShaderStorage();

    /**
     * @brief Packs the entities with a given tag that are near the player's view and uploads them.
     *
     * Those that can shade the nearest cascade come first, then the next, and so on.
     * @param tag Entity tag to collect.
     * @param staging CPU buffer to pack into; its previous contents are discarded.
     * @param instances GPU buffer to fill.
     * @param capacity Maximum number of instances to upload.
     * @param[out] casters How many of them each cascade needs.
     */
    void streamOrbInstances(const std::string& tag, std::vector<OrbData>& staging,
                            OrbInstanceBuffer& instances, std::size_t capacity, CasterCounts& casters);

    // =========================================================================
    // Terrain Query Helpers
    // =========================================================================

    /**
     * @brief Measures camera height distance above terrain surface.
     * @param cameraPos 3D camera location in world space.
     * @return Distance scalar in meters above ground level.
     */
    float getCameraHeightAboveGround(const sf::Vector3f& cameraPos) const;

    /**
     * @brief Queries terrain height elevation at world XZ coordinates.
     * @param x World space X position coordinate.
     * @param z World space Z position coordinate.
     * @return Elevation height in meters.
     */
    float heightAt(float x, float z) const {
        return Topography::heightAt(getTerrainContext(), sf::Vector2f(x, z));
    }

    /**
     * @brief Queries terrain surface normal vector at world XZ coordinates.
     * @param x World space X position coordinate.
     * @param z World space Z position coordinate.
     * @return Normalized 3D surface normal vector.
     */
    sf::Vector3f normalAt(float x, float z) const {
        return Topography::normalAt(getTerrainContext(), sf::Vector2f(x, z));
    }

    /// The deck of a bridge that carries whatever is at a place. Something below the deck only has the terrain.
    std::optional<Bridge::Deck> deckBelow(const glm::vec3& place) const;

    /// The same for a bridge or a boulder, whichever is higher.
    std::optional<Bridge::Deck> standBelow(const glm::vec3& place) const;

    /// Height of what there is to stand on for something at a height of `from`: a bridge, a boulder or the terrain.
    float floorAt(float x, float from, float z) const {
        const auto stand = standBelow({ x, from, z });
        return stand ? stand->height : heightAt(x, z);
    }

    /// Normal of the same.
    glm::vec3 floorNormalAt(float x, float from, float z) const {
        const auto stand = standBelow({ x, from, z });
        if (stand) return stand->normal;
        const sf::Vector3f normal = normalAt(x, z);
        return { normal.x, normal.y, normal.z };
    }

    /// Height of the underside of a bridge above a place, or far up.
    float ceilingAt(const glm::vec3& place) const;

    /// What the follow camera takes for the ground while it looks at something at a place.
    float cameraFloorAt(float x, float z, const glm::vec3& subject) const;

    void placeWaitingBridges();
    void addBridge(const BridgeLine& line);

    // =========================================================================
    // Coordinate and Color Utilities
    // =========================================================================

    /**
     * @brief Converts SFML color object to GLSL vector 3 normalized format.
     * @param color Input SFML color.
     * @return Normalized RGB vector in range $[0.0, 1.0]$.
     */
    sf::Glsl::Vec3 colorToShader(const sf::Color& color);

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

    /** @brief Renders ImGui diagnostic overlays, performance counters, and tweak menus. */
    void sGUI();

    /** @brief Main scene update tick handler called once per frame. */
    void update() override;

    /** @brief Handles user input actions dispatched by primary game loop. */
    void sDoAction(const Action& action) override;

    /** @brief Takes over the sticks and triggers of the controller. */
    void sPad(const PadState& pad) override;

    /** @brief What the player chose in the options, except while choosing a character. */
    std::string_view actionFor(const Input& input) const override;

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