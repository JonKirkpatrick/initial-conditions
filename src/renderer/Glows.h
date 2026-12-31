/**
 * @file Glows.h
 * @brief Draws flames, sparks and fireflies over the finished picture.
 */

#pragma once

#include "environment/SmallLights.h"

#include <GL/glew.h>
#include <vector>

/**
 * @brief Draws them all in one call, as flat shapes that face the camera.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class Glows
{
public:
    Glows();
    ~Glows();

    Glows(const Glows&) = delete;
    Glows& operator=(const Glows&) = delete;

    /**
     * @brief Draws over a finished sea and its depth, with blending on. Leaves the blending as SplashDrop and glass expect it.
     * @param depth Of the land, for flames to fade where they touch something. Stays bound to unit 0.
     */
    void draw(const std::vector<Glow>& glows, GLuint depth) const;

private:
    GLuint m_program = 0;
    GLuint m_vao     = 0;
    GLuint m_buffer  = 0;
};
