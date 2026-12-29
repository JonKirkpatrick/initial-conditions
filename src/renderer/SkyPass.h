/**
 * @file SkyPass.h
 * @brief The sky behind everything, and a map of it for the sea to reflect.
 */

#pragma once

#include "environment/Astro.hpp"

#include <GL/glew.h>
#include <SFML/System/Vector2.hpp>

class Clouds;
class WaterSurface;

/**
 * @brief Draws the sun, moon, stars and clouds.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class SkyPass
{
public:
    SkyPass();
    ~SkyPass();

    SkyPass(const SkyPass&) = delete;
    SkyPass& operator=(const SkyPass&) = delete;

    /** @brief Clears the window and fills it with the sky. */
    void render(sf::Vector2u windowSize, const Astro::State& astro, const Clouds& clouds, GLuint fullscreenVAO);

    /** @brief Draws the whole sky into the map that the sea reflects. */
    void renderMap(WaterSurface& water, const Astro::State& astro, const Clouds& clouds, GLuint fullscreenVAO);

private:
    /** @brief Loads and uploads sky cubemap textures to OpenGL context. */
    void initializeSkyCubemap();

    /** @brief Uploads the moon image to a texture of exactly its own size. */
    void initMoonTexture();

    GLuint              m_skyProgram;                                      ///< Shader program for skybox/celestial dome.
    unsigned int        m_skyCubemapHandle      = 0;     ///< Belongs to Assets, which shares it with later scenes.
    bool                m_skyCubemapReady       = false; ///< Availability flag for sky cubemap.
    GLuint              m_moonTexture = 0;              ///< Moon surface diffuse texture.
};
