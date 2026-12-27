/**
 * @file WaterSurface.h
 * @brief Ripples on the sea, and a picture of the sky for it to reflect.
 */

#pragma once

#include <GL/glew.h>

/**
 * @brief Holds the textures that ocean.frag needs to look like water.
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

    /** @brief Starts drawing the reflected sky, and makes its program current. */
    void beginSkyMap();

    /** @brief Finishes it by making the blurred versions that rough water reflects. */
    void endSkyMap();

    /** @brief Gives the current program both textures. */
    void bind(int skyMapUnit, int ripplesUnit) const;

private:
    static constexpr int SKY_MAP_SIZE = 256;
    static constexpr int RIPPLES_SIZE = 256;

    void makeRipples();
    void makeSkyMap();

    GLuint m_skyMapProgram = 0;
    GLuint m_ripples       = 0; ///< Slopes of small waves, which repeat without a seam.
    GLuint m_skyMap        = 0; ///< The sky above the camera, see common/water.glsl.
    GLuint m_skyMapFBO     = 0;
};
