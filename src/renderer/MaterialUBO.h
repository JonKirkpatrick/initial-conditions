/**
 * @file MaterialUBO.h
 * @brief Uniform Buffer Object (UBO) layout and management for material data.
 * 
 * Defines std140-aligned PBR material properties passed to shaders via 
 * Uniform Buffer Objects (`GL_UNIFORM_BUFFER`).
 */

#pragma once
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <vector>
#include <glm/glm.hpp>
#include <GL/glew.h>

/**
 * @brief Packed 64-byte PBR material property payload for GPU uniform blocks.
 * 
 * Standardized std140 memory layout containing surface tint, microfacet rough/metal attributes,
 * UV scale/offset parameters, and pipeline behavior bitmasks.
 */
struct MaterialData {
    // === Block 1: Base Color / Surface Tint ===
    glm::vec4 albedoTint    = glm::vec4(1.0f); ///< Base surface tint multiplier (RGBA).

    // === Block 2: Physically-Based Material Attributes ===
    float roughness         = 0.5f;   ///< Microfacet roughness [0.0 = mirror smooth, 1.0 = rough matte].
    float metallic          = 0.0f;   ///< Metalness factor [0.0 = dielectric, 1.0 = pure metallic].
    float emissiveIntensity = 0.0f;   ///< Self-illumination emission multiplier.
    float specularReflectance = 0.04f; ///< Base dielectric Fresnel reflectivity $F_0$ (standard default $0.04$).

    // === Block 3: Texture Mapping Properties ===
    glm::vec2 uvScale       = glm::vec2(1.0f, 1.0f); ///< UV coordinate tiling multiplier $(U_{scale}, V_{scale})$.
    glm::vec2 uvOffset      = glm::vec2(0.0f, 0.0f); ///< UV coordinate translation offset $(U_{offset}, V_{offset})$.

    // === Block 4: Pipeline Behavior & Logic ===
    uint32_t materialFlags  = 0;      ///< Feature bitmask flags (e.g. Bit 0: Unlit, Bit 1: Two-Sided).
    float spare0            = 0.0f;   ///< Reserved padding element for std140 alignment.
    float spare1            = 0.0f;   ///< Reserved padding element for std140 alignment.
    float spare2            = 0.0f;   ///< Reserved padding element for std140 alignment.
};

// Perfectly aligned to a clean 64 bytes (four 16-byte chunks)
static_assert(sizeof(MaterialData) == 64, "MaterialData alignment mismatch");

/**
 * @brief Wrapper class managing an OpenGL Uniform Buffer Object (UBO) for materials.
 */
class MaterialUBO {
public:
    static constexpr GLuint      kBindingPoint = 4;   ///< Uniform block slot used in ubos/material.glsl.
    static constexpr std::size_t kMaxEntries   = 256; ///< Table size; covers every 8-bit index the G-buffer can hold.

    /**
     * @brief Constructs UBO manager and generates OpenGL buffer handle.
     */
    MaterialUBO() { glGenBuffers(1, &m_ubo); }

    /**
     * @brief Destructor releasing OpenGL UBO resources.
     */
    ~MaterialUBO() { glDeleteBuffers(1, &m_ubo); }

    /**
     * @brief Uploads a collection of materials to GPU memory (`GL_STATIC_DRAW`).
     * @param materials Vector of `MaterialData` structures to upload.
     */
    void upload(const std::vector<MaterialData>& materials) {
        if (materials.size() > kMaxEntries) {
            std::cerr << "MaterialUBO: " << materials.size() << " entries exceed the limit of "
                      << kMaxEntries << "; extra entries are ignored" << std::endl;
        }
        const std::size_t count = std::min(materials.size(), kMaxEntries);

        // The buffer must cover the whole block declared in GLSL, so allocate the
        // full table. Zero-filled entries keep unused indices well defined.
        std::vector<MaterialData> table(kMaxEntries, MaterialData{ .albedoTint = glm::vec4(0.0f), .roughness = 0.0f, .specularReflectance = 0.0f, .uvScale = glm::vec2(0.0f) });
        std::copy_n(materials.begin(), count, table.begin());

        glBindBuffer(GL_UNIFORM_BUFFER, m_ubo);
        glBufferData(GL_UNIFORM_BUFFER, table.size() * sizeof(MaterialData), table.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
        m_count = static_cast<int>(count);
    }

    /**
     * @brief Updates a single material entry in the GPU buffer.
     * @param index Zero-based material array index to modify.
     * @param m Updated `MaterialData` structure.
     */
    void updateOne(int index, const MaterialData& m) {
        glBindBuffer(GL_UNIFORM_BUFFER, m_ubo);
        glBufferSubData(GL_UNIFORM_BUFFER, index * sizeof(MaterialData), sizeof(MaterialData), &m);
    }

    /**
     * @brief Binds the UBO to a specified indexed uniform buffer binding point.
     * @param bindingPoint Target uniform block binding slot (defaults to `kBindingPoint`).
     */
    void bind(GLuint bindingPoint = kBindingPoint) const {
        glBindBufferBase(GL_UNIFORM_BUFFER, bindingPoint, m_ubo);
    }

    /**
     * @brief Gets total count of materials active in GPU buffer.
     * @return Number of uploaded `MaterialData` elements.
     */
    int count() const { return m_count; }

private:
    GLuint m_ubo  = 0; ///< OpenGL Uniform Buffer Object handle.
    int    m_count = 0; ///< Count of material entries currently allocated on GPU.
};
