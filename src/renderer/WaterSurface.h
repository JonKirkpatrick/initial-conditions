/**
 * @file WaterSurface.h
 * @brief Waves and ripples on the sea, and a picture of the sky for it to reflect.
 */

#pragma once

#include <GL/glew.h>
#include <array>
#include <glm/glm.hpp>

/**
 * @brief Works out the waves from the wind, and holds the textures that ocean.frag needs.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class WaterSurface
{
public:
    /** @brief Makes the ripples, and the texture to draw the sky into. */
    WaterSurface();
    ~WaterSurface();

    WaterSurface(const WaterSurface&) = delete;
    WaterSurface& operator=(const WaterSurface&) = delete;

    /**
     * @brief Moves the waves, and lets a change of wind build up over a few seconds.
     * @param dt Time since the last frame in seconds.
     * @param windDirection Way the wind blows, as X and Z.
     * @param windSpeed Speed of the wind in metres per second.
     * @param cameraXZ Where the waves stay in step while the wind turns them.
     */
    void update(float dt, const glm::vec2& windDirection, float windSpeed, const glm::vec2& cameraXZ);

    /** @brief The surface at one place, the same as ocean.vert draws it. */
    struct Point
    {
        float     height;   ///< Above the sea level.
        glm::vec3 normal;
        glm::vec3 velocity; ///< Of the water, in metres per second.
    };

    /**
     * @brief Works out the surface at a place, for things that float.
     * @param xz World X and Z.
     * @param depth Metres of still water there.
     * @param seaLevel Height of the sea without waves.
     */
    Point surfaceAt(const glm::vec2& xz, float depth, float seaLevel) const;

    /** @brief Metres above the sea level that no wave exceeds. */
    float highestWave() const;

    /** @brief Starts drawing the reflected sky, and makes its program current. */
    void beginSkyMap();

    /** @brief Finishes it by making the blurred versions that rough water reflects. */
    void endSkyMap();

    /** @brief Gives the current program both textures, the waves and the ripples. */
    void bind(int skyMapUnit, int ripplesUnit) const;

private:
    static constexpr int WAVES        = 14; ///< Must match common/water.glsl
    static constexpr int SWELLS       = 2;  ///< Those of them that come from storms far away.
    static constexpr int LAYERS       = 3;  ///< Of ripples. Must match ocean.frag
    static constexpr int SKY_MAP_SIZE = 256;
    static constexpr int RIPPLES_SIZE = 256;

    struct Wave
    {
        glm::dvec2 vector{0.0}; ///< Direction times radians per metre.
        double     height = 0.0;///< Metres from the middle to the crest.
        double     phase  = 0.0;///< Radians along the wave at m_origin.
    };

    struct Layer
    {
        glm::dvec2 across{0.0}; ///< Direction divided by the size of a tile.
        glm::dvec2 offset{0.0}; ///< Place in the tile at m_origin.
    };

    void makeRipples();
    void makeSkyMap();

    std::array<Wave, WAVES>   m_waves;
    std::array<Layer, LAYERS> m_layers;
    glm::vec2 m_origin{0.0f};     ///< Where phases are counted from.
    glm::vec2 m_wind{0.0f};       ///< The wind as the sea feels it, in metres per second.
    bool      m_started = false;
    float     m_rippleStrength = 0.0f;
    float     m_whitecaps = 0.0f; ///< 0 in light wind, 1 in strong wind.

    GLuint m_skyMapProgram = 0;
    GLuint m_ripples       = 0; ///< Slopes of small waves, which repeat without a seam.
    GLuint m_skyMap        = 0; ///< The sky above the camera, see common/water.glsl.
    GLuint m_skyMapFBO     = 0;
};
