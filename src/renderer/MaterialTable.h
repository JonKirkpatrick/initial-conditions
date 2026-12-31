/**
 * @file MaterialTable.h
 * @brief The colours and surfaces of everything, for the lighting shader to look up by number.
 */

#pragma once
#include <GL/glew.h>
#include <algorithm>
#include <cstddef>
#include <glm/glm.hpp>
#include <iostream>
#include <vector>

/**
 * @brief One material. Member order must match common/materials.glsl.
 */
struct MaterialData {
    glm::vec4 albedoTint    = glm::vec4(1.0f); ///< Base surface tint multiplier (RGBA).

    float roughness         = 0.5f;   ///< 0 is as smooth as a mirror, 1 is matte.
    float metallic          = 0.0f;   ///< 0 for everything but metal, 1 for metal.
    float emissiveIntensity = 0.0f;   ///< Self-illumination emission multiplier.
    float specularReflectance = 0.04f; ///< How much it reflects when looked at straight on.
};
static_assert(sizeof(MaterialData) == 32, "MaterialData must be two texels");

/**
 * @brief The materials in a buffer that shaders read as a texture, since OpenGL 4.1 has no room for so many in a uniform block.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class MaterialTable {
public:
    /// How many fit. Terrain and orbs can only use the first 256, see common/materials.glsl.
    static constexpr std::size_t MOST = 2048;

    MaterialTable()
    {
        glGenBuffers(1, &m_buffer);
        glGenTextures(1, &m_texture);
    }
    ~MaterialTable()
    {
        glDeleteTextures(1, &m_texture);
        glDeleteBuffers(1, &m_buffer);
    }
    MaterialTable(const MaterialTable&) = delete;
    MaterialTable& operator=(const MaterialTable&) = delete;

    /** @brief Replaces all of them. */
    void upload(const std::vector<MaterialData>& materials)
    {
        if (materials.size() > MOST)
            std::cerr << "There are " << materials.size() << " materials, and only the first " << MOST << " count" << std::endl;

        // The rest is black, so that an unused number is well defined
        std::vector<MaterialData> table(MOST, MaterialData{ .albedoTint = glm::vec4(0.0f), .roughness = 0.0f, .specularReflectance = 0.0f });
        std::copy_n(materials.begin(), std::min(materials.size(), MOST), table.begin());

        glBindBuffer(GL_TEXTURE_BUFFER, m_buffer);
        glBufferData(GL_TEXTURE_BUFFER, table.size() * sizeof(MaterialData), table.data(), GL_STATIC_DRAW);
        glBindTexture(GL_TEXTURE_BUFFER, m_texture);
        glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, m_buffer);
        glBindTexture(GL_TEXTURE_BUFFER, 0);
        glBindBuffer(GL_TEXTURE_BUFFER, 0);
    }

    /** @brief Changes one of them. */
    void updateOne(int index, const MaterialData& material)
    {
        glBindBuffer(GL_TEXTURE_BUFFER, m_buffer);
        glBufferSubData(GL_TEXTURE_BUFFER, index * sizeof(MaterialData), sizeof(MaterialData), &material);
        glBindBuffer(GL_TEXTURE_BUFFER, 0);
    }

    /** @brief Binds it to a texture unit. */
    void bind(int unit) const
    {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_BUFFER, m_texture);
    }

private:
    GLuint m_buffer  = 0;
    GLuint m_texture = 0;
};
