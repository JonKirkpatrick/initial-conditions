/**
 * @file Clouds.h
 * @brief Clouds that drift with the wind, and the shadow they cast.
 */

#pragma once

#include <GL/glew.h>
#include <glm/glm.hpp>

/**
 * @brief Holds the shapes of the clouds, and draws them and their shadow into textures.
 *
 * The sky, land and sea shaders then look the results up. The shapes are made from noise when this
 * is created. See common/clouds.glsl for how they turn into clouds.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class Clouds
{
public:
    /** @brief Makes the shapes, and the textures to draw into. */
    Clouds(unsigned int viewportWidth, unsigned int viewportHeight);
    ~Clouds();

    Clouds(const Clouds&) = delete;
    Clouds& operator=(const Clouds&) = delete;

    /**
     * @brief Lets the wind move the clouds.
     * @param dt Time since the last frame in seconds.
     * @param windDirection Way the wind blows, as X and Z.
     * @param windSpeed Speed of the wind near the ground.
     */
    void drift(float dt, const glm::vec2& windDirection, float windSpeed);

    /** @brief How far the wind has carried them, for EnvironmentBlock. */
    glm::vec2 offset() const { return glm::vec2(m_offset); }

    /** @brief How far their billows have risen, for EnvironmentBlock. */
    float rise() const { return static_cast<float>(m_rise); }

    /** @brief Middle of the shadow map for a camera position, for EnvironmentBlock. */
    static glm::vec2 shadowCentre(const glm::vec3& cameraPos, const glm::vec3& sunDirection);

    /**
     * @brief Draws the clouds and their shadow. EnvironmentBlock and CameraBlock must be up to date.
     * @param depthTexture Depth of the scene, so that clouds behind land can be skipped.
     * @param fullscreenVAO Vertex array for a triangle that covers the screen.
     */
    void render(GLuint depthTexture, GLuint fullscreenVAO);

    /** @brief The clouds as last drawn, for the sky. */
    GLuint image() const { return m_image; }

    /** @brief Gives the current program the textures behind cloudShadow. */
    void bind(int weatherUnit, int shadowUnit) const;

    /** @brief Gives the current program the shapes of the clouds, for marchClouds. */
    void bindShapes(int weatherUnit, int shapeUnit) const;

private:
    // These must match common/clouds.glsl
    static constexpr double WEATHER_TILE = 16384.0; ///< Metres after which the clouds repeat.
    static constexpr double SHAPE_TILE   = 2048.0;  ///< Metres after which their billows repeat.
    static constexpr float  SHADOW_SPAN  = 12288.0f;///< Metres across the shadow map.

    static constexpr int WEATHER_SIZE = 512;
    static constexpr int SHAPE_SIZE   = 64;
    static constexpr int SHADOW_SIZE  = 384;

    void makeWeather();
    void makeShape();

    GLuint m_cloudProgram  = 0;
    GLuint m_shadowProgram = 0;

    GLuint m_weather     = 0; ///< Where clouds form, from above.
    GLuint m_shape       = 0; ///< Billows, as a volume.
    GLuint m_image       = 0;
    GLuint m_imageFBO    = 0;
    GLuint m_shadow      = 0;
    GLuint m_shadowFBO   = 0;
    int    m_imageWidth  = 0;
    int    m_imageHeight = 0;

    glm::dvec2 m_offset{0.0};
    double     m_rise = 0.0;
};
