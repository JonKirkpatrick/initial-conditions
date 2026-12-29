/**
 * @file ShadowMaps.h
 * @brief The shadows of the sun, in several maps that reach further and further from the camera.
 */

#pragma once

#include "ecs/ComponentTypes.hpp"

#include <GL/glew.h>
#include <SFML/System/Vector2.hpp>
#include <array>
#include <functional>
#include <glm/glm.hpp>

class TerrainPatches;
class TerrainStreamer;

/**
 * @brief Draws the depth of the world as the sun sees it, once for each cascade.
 *
 * common/shadows.glsl reads the maps. Must be created and destroyed while the window's OpenGL
 * context is active.
 */
class ShadowMaps
{
public:
    static constexpr int    NUM_CASCADES                            = 5;     ///< Total number of active shadow map cascades. Must match shadows.glsl.
    static constexpr int    FAR_CASCADE                             = NUM_CASCADES - 1; ///< Holds terrain only, and is kept from frame to frame.
    static constexpr int    NUM_FINE_SHADOW_CASCADES                = 2;     ///< Nearest cascades drawn with full-detail terrain, the rest at half. Raise if terrain shows false shadows up close.
    /// Metres from the camera to where each cascade ends. Closer ends give sharper shadows.
    static constexpr float  CASCADE_ENDS[NUM_CASCADES]              = { 14.0f, 42.0f, 130.0f, 400.0f, 4600.0f };

    ShadowMaps();
    ~ShadowMaps();

    ShadowMaps(const ShadowMaps&) = delete;
    ShadowMaps& operator=(const ShadowMaps&) = delete;

    /**
     * @brief Draws the maps for this frame. Leaves the window's framebuffer bound.
     * @param sunDirection Towards the sun.
     * @param drawCasters Draws whatever stands on the land into a cascade. Not called for the far one.
     */
    void render(const CTransform3D& camTransform, const CCamera& camData, const glm::vec3& sunDirection,
                TerrainStreamer& terrain, TerrainPatches& terrainPatches, const std::function<void(int)>& drawCasters);

    /** @brief Gives the current program the maps, for common/shadows.glsl. */
    void bind(int unit) const;

    /** @brief From positions relative to the camera to a place in a cascade. */
    const glm::mat4& lightViewProj(int cascade) const { return m_lightViewProjCascades[cascade]; }

private:
    /** @brief Allocates 2D Texture Array and framebuffer for Cascaded Shadow Mapping. */
    void initializeShadowMap(unsigned int size);

    /** @brief Releases shadow mapping textures and framebuffer handles. */
    void destroyShadowMap();

    /** @brief Fits a shadow cascade around the camera's view, and works out its light matrix. */
    void fitCascade(int cascade, const CTransform3D& camTransform, const CCamera& camData, const glm::vec3& sunDirection);

    GLuint                  m_terrainShadowProgram;                  ///< Shader program for terrain shadow map depth render.
    GLuint                  m_shadowFBO                             = 0;     ///< Shadow map depth generation framebuffer.
    GLuint                  m_shadowDepthTexArray                   = 0;     ///< 2D Texture Array (`GL_TEXTURE_2D_ARRAY`) for CSM cascade depth maps.
    unsigned int            m_shadowMapSize                         = 2048;  ///< Resolution dimension per cascade shadow slice.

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
};
