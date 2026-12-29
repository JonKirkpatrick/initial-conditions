/**
 * @file OrbPass.h
 * @brief Draws the orbs: creatures and fancies, and their shadows.
 */

#pragma once

#include "ecs/EntityManager.hpp"
#include "renderer/OrbInstanceBuffer.h"
#include "renderer/ShadowMaps.h"

#include <GL/glew.h>
#include <array>
#include <cstddef>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

/**
 * @brief Draws each orb as a box, in which the shaders find its round shape.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class OrbPass
{
public:
    OrbPass();
    ~OrbPass();

    OrbPass(const OrbPass&) = delete;
    OrbPass& operator=(const OrbPass&) = delete;

    /** @brief Collects the orbs near the player for this frame. */
    void update(const EntityManager& entities, const CTransform3D& playerTransform, const glm::vec3& sunDirection);

    /** @brief Draws the creatures into the framebuffer that is bound. */
    void renderCreatures();

    /**
     * @brief Draws the fancies into the framebuffer that is bound.
     * @param hiddenAt Centre of one to leave out. It still casts a shadow.
     */
    void renderFancies(const std::optional<glm::vec3>& hiddenAt);

    /** @brief Draws all of them into one of the shadow maps. */
    void drawShadows(int cascade, const glm::mat4& lightViewProj);

private:
    /// How many orbs from the start of an instance buffer can cast a shadow into each cascade.
    using CasterCounts = std::array<int, ShadowMaps::NUM_CASCADES>;

    /** @brief Builds unit vertex cube geometry for sphere impostors. */
    void buildVertexCube();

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
    void streamOrbInstances(const EntityManager& entities, const CTransform3D& playerTransform, const glm::vec3& sunDirection,
                            const std::string& tag, std::vector<OrbData>& staging,
                            OrbInstanceBuffer& instances, std::size_t capacity, CasterCounts& casters);

    GLuint              m_OrbCreatureProgram;     ///< Shader program for instanced orb creatures.
    GLuint              m_orbFancyProgram;        ///< Shader program for instanced orb fancy characters.
    GLuint              m_orbShadowProgram;       ///< Shader program for orb creature shadow depth render.
    GLuint              m_orbFancyShadowProgram;  ///< Shader program for orb fancy shadow depth render.

    GLuint              m_cubeVAO                                   = 0;    ///< Impostor cube vertex array object.
    GLuint              m_fancyVAO                                  = 0;    ///< Impostor cube vertex array object with orb fancy instances.
    GLuint              m_cubeVBO                                   = 0;    ///< Impostor cube vertex buffer object.
    GLuint              m_cubeEBO                                   = 0;    ///< Impostor cube index buffer object.

    static constexpr std::size_t    MAX_ORB_CAPACITY = 256000;          ///< Maximum GPU capacity for orb creature instance buffer.
    OrbInstanceBuffer               m_orbInstances{MAX_ORB_CAPACITY};   ///< Per-instance vertex buffer for orbs.
    CasterCounts                    m_orbCasters{};                     ///< For orb creatures.
    CasterCounts                    m_fancyCasters{};                   ///< For orb fancies.

    std::vector<OrbData>            m_orbStagingBuffer;                 ///< CPU staging vector for packing active orb instances.

    static constexpr std::size_t    MAX_FANCY_CAPACITY = 16384;             ///< Maximum GPU capacity for orb fancy instance buffer.
    OrbInstanceBuffer               m_fancyInstances{MAX_FANCY_CAPACITY};   ///< Per-instance vertex buffer for orb fancies.
    std::vector<OrbData>            m_fancyStagingBuffer;                   ///< CPU staging vector for packing active orb fancy instances.
};
