/**
 * @file SpeciesUBO.h
 * @brief Uniform Buffer Object (UBO) layout and management for species-specific ocular properties.
 * 
 * Defines std140-aligned ocular species parameters (iris color/radius, sclera tint, and tapetum 
 * lucidum eye-shine properties) uploaded to the GPU for procedural eye and creature rendering shaders.
 */

#pragma once
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <vector>
#include <GL/glew.h>
#include <glm/glm.hpp>

/**
 * @brief Packed 48-byte species ocular property payload for GPU uniform blocks.
 * 
 * Standardized std140 memory layout containing iris dimensions, scleral color tints,
 * and tapetum lucidum presence/color metrics.
 */
struct SpeciesData {
    glm::vec4 irisColourAndRadius;       ///< XYZ iris RGB color tint + W relative iris radius scale.
    glm::vec4 scleraColour;              ///< XYZ sclera RGB color tint + W reserved padding slot.
    glm::vec4 tapetumColourAndPresence;  ///< XYZ tapetum lucidum eye-shine RGB color + W presence flag [0.0 = absent, 1.0 = present].
};

static_assert(sizeof(SpeciesData) == 48, "SpeciesData must be exactly 48 bytes");

/**
 * @brief Wrapper class managing an OpenGL Uniform Buffer Object (UBO) for species eye parameters.
 */
class SpeciesUBO {
public:
    static constexpr GLuint      kBindingPoint = 3;   ///< Uniform block slot used in ubos/species.glsl.
    static constexpr std::size_t kMaxEntries   = 128; ///< Table size; covers every 7-bit index the G-buffer can hold.

    /**
     * @brief Constructs UBO manager and generates OpenGL buffer handle.
     */
    SpeciesUBO() {
        glGenBuffers(1, &m_ubo);
    }

    /**
     * @brief Destructor releasing OpenGL UBO resources.
     */
    ~SpeciesUBO() {
        glDeleteBuffers(1, &m_ubo);
    }

    /**
     * @brief Uploads species definition table to GPU memory (`GL_STATIC_DRAW`).
     * 
     * Intended to be invoked once during system initialization or scene setup.
     * @param species Vector of `SpeciesData` structures to upload.
     */
    void upload(const std::vector<SpeciesData>& species) {
        if (species.size() > kMaxEntries) {
            std::cerr << "SpeciesUBO: " << species.size() << " entries exceed the limit of "
                      << kMaxEntries << "; extra entries are ignored" << std::endl;
        }
        const std::size_t count = std::min(species.size(), kMaxEntries);

        // The buffer must cover the whole block declared in GLSL, so allocate the
        // full table. Zero-filled entries keep unused indices well defined.
        std::vector<SpeciesData> table(kMaxEntries, SpeciesData{});
        std::copy_n(species.begin(), count, table.begin());

        glBindBuffer(GL_UNIFORM_BUFFER, m_ubo);
        glBufferData(GL_UNIFORM_BUFFER, table.size() * sizeof(SpeciesData), table.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
        m_count = static_cast<int>(count);
    }

    /**
     * @brief Updates a single species entry in the GPU buffer.
     * 
     * Useful for live material tweaking or asset hot-reloading at runtime.
     * @param index Zero-based species array index to modify.
     * @param s Updated `SpeciesData` structure.
     */
    void updateOne(int index, const SpeciesData& s) {
        glBindBuffer(GL_UNIFORM_BUFFER, m_ubo);
        glBufferSubData(GL_UNIFORM_BUFFER,
                        index * sizeof(SpeciesData),
                        sizeof(SpeciesData),
                        &s);
    }

    /**
     * @brief Binds the UBO to a specified indexed uniform buffer binding point.
     * @param bindingPoint Target uniform block binding slot (defaults to `kBindingPoint`).
     */
    void bind(GLuint bindingPoint = kBindingPoint) const {
        glBindBufferBase(GL_UNIFORM_BUFFER, bindingPoint, m_ubo);
    }

    /**
     * @brief Gets total count of species definitions active in GPU memory.
     * @return Number of uploaded `SpeciesData` elements.
     */
    int count() const { return m_count; }

private:
    GLuint m_ubo  = 0; ///< OpenGL Uniform Buffer Object handle.
    int    m_count = 0; ///< Count of species entries currently allocated on GPU.
};
