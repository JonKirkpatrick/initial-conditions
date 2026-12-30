/**
 * @file OceanPass.h
 * @brief Draws the sea, lakes and rivers over the finished picture.
 */

#pragma once

#include "ecs/ComponentTypes.hpp"
#include "renderer/InlandPatches.h"
#include "renderer/SeaPatches.h"

#include <GL/glew.h>
#include <array>
#include <cstddef>
#include <glm/glm.hpp>
#include <memory>

class Clouds;
class ShadowMaps;
class Splashes;
class TerrainStreamer;
class WaterSurface;

/**
 * @brief Draws the sea, with its waves, foam and shadows, and the sky it reflects.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class OceanPass
{
public:
    static constexpr std::size_t CABINS = 4; ///< Must match ocean.frag.

    /** @brief Boats that the sea stays out of: for each a place, with w = 1, and a rotation. */
    using Cabins = std::array<glm::vec4, CABINS * 2>;

    /** @brief What the sea is drawn from. */
    struct Inputs
    {
        const CTransform3D& camTransform;
        const CCamera&      camData;
        float               seaLevel;
        glm::vec4           underwaterEye; ///< For common/underwater.glsl.
        glm::vec3           nightAmbientFloor;
        Cabins              cabins;
        GLuint              depth; ///< Texture with the depth of the world.
        const ShadowMaps&   shadowMaps;
        const WaterSurface& water;
        const Clouds&       clouds;
        const Splashes&     splashes;
        TerrainStreamer&    terrain;
    };

    OceanPass();

    OceanPass(const OceanPass&) = delete;
    OceanPass& operator=(const OceanPass&) = delete;

    /**
     * @brief Draws the sea. The window must hold the depth of the world.
     *
     * Its textures stay bound until `end()`, for drops and glass: the map of the sky in unit 2.
     */
    void begin(const Inputs& scene);

    /** @brief Puts OpenGL back as it was. */
    void end();

private:
    /** @brief Makes a program current and gives it everything that ocean.frag needs. */
    void use(GLuint program, const Inputs& scene) const;

    GLuint              m_inlandProgram;                        ///< For lakes and rivers.
    InlandPatches       m_inlandPatches;
    GLuint              m_oceanProgram;                                      ///< Shader program for dynamic ocean surface waves.
    std::unique_ptr<SeaPatches>   m_seaPatches;                         ///< Mesh of the sea around the camera.
    GLint               m_previousPolygonMode[2]{};                 ///< From before `begin()`.
    GLboolean           m_cullWasEnabled = GL_FALSE;                ///< From before `begin()`.
};
