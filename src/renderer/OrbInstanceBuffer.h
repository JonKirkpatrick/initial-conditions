/**
 * @file OrbInstanceBuffer.h
 * @brief GPU per-instance vertex buffer layout and streaming manager for ocular orb instances.
 * 
 * Manages streaming instance data for dynamic eyes/orbs (gaze directions, pupil dilations, eyelid closures,
 * coordinate orientation basis vectors, and species indexing) passed to procedural eye rendering shaders.
 * 
 * Instances are read as divisor-1 vertex attributes rather than from a shader storage buffer, which
 * keeps the orb instance path within OpenGL 4.1 (the newest version available on macOS).
 */

#pragma once
#include <vector>
#include <algorithm>
#include <cstddef>
#include <GL/glew.h>
#include <glm/glm.hpp>

/**
 * @brief Packed 80-byte ocular orb instance payload, read by shaders as five vec4 attributes.
 * 
 * Member order must match the a_orb* attribute locations in shader_locations.json and the
 * OrbData struct in shaders/orb/orbData.glsl.
 */
struct OrbData {
    glm::vec4 centreAndSpeciesIdx;             ///< XYZ orb center position + W species index identifier.
    glm::vec4 forwardAndRadius;                ///< XYZ local forward basis vector + W orb sphere radius.
    glm::vec4 rightPadded;                     ///< XYZ local right basis vector + W reserved padding slot.
    glm::vec4 upPadded;                        ///< XYZ local up basis vector + W reserved padding slot.
    glm::vec4 gazeDirDilationAndEyelidClosure; ///< XY gaze direction offset, Z pupil dilation factor [0,1], W eyelid closure fraction [0,1].
};
static_assert(sizeof(OrbData) == 80, "OrbData must be exactly 80 bytes");

/**
 * @brief Dynamic OpenGL instance buffer with streaming buffer-orphaning strategy for orb render batches.
 */
class OrbInstanceBuffer {
public:
    static constexpr GLuint kFirstAttribute = 1; ///< First instance attribute location (0 is the cube position).
    static constexpr GLuint kAttributeCount = sizeof(OrbData) / sizeof(glm::vec4); ///< Number of vec4 attributes per orb.

    /**
     * @brief Constructs the instance buffer and pre-allocates fixed GPU capacity.
     * @param maxCapacity Maximum number of `OrbData` instances allocated on the GPU. Defaults to 256,000.
     */
    explicit OrbInstanceBuffer(std::size_t maxCapacity = 256000)
        : m_capacity(maxCapacity) 
    {
        glGenBuffers(1, &m_vbo);
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        
        // Allocate fixed capacity ONCE. Passes nullptr so no CPU data is sent yet.
        glBufferData(GL_ARRAY_BUFFER, 
                     m_capacity * sizeof(OrbData), 
                     nullptr, 
                     GL_STREAM_DRAW);
                     
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    /**
     * @brief Destructor releasing the OpenGL buffer handle.
     */
    ~OrbInstanceBuffer() {
        if (m_vbo) {
            glDeleteBuffers(1, &m_vbo);
        }
    }

    // Prevent accidental copying
    OrbInstanceBuffer(const OrbInstanceBuffer&) = delete;
    OrbInstanceBuffer& operator=(const OrbInstanceBuffer&) = delete;

    /**
     * @brief Streams new frame orb instance data to the GPU using buffer-orphaning.
     * 
     * Re-allocates backing storage with `nullptr` to orphan the previous buffer 
     * (avoiding GPU synchronization stalls) and writes active slice via `glBufferSubData`.
     * The buffer name is unchanged, so vertex arrays that reference it stay valid.
     * 
     * @param data Pointer to contiguous array of `OrbData` instances.
     * @param count Number of valid instances to upload.
     */
    void update(const OrbData* data, std::size_t count) 
    {
        if (count == 0 || !data) 
        {
            m_activeCount = 0;
            return;
        }

        m_activeCount = std::min(count, m_capacity);

        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);

        // Orphan only what we're about to write, not the full reserved capacity.
        glBufferData(GL_ARRAY_BUFFER,
                    m_activeCount * sizeof(OrbData),
                    nullptr,
                    GL_STREAM_DRAW);

        glBufferSubData(GL_ARRAY_BUFFER, 0,
                        m_activeCount * sizeof(OrbData),
                        data);

        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    /**
     * @brief Records the per-instance attributes into the currently bound vertex array.
     * 
     * Only needs to run once per vertex array; later `update()` calls are picked up automatically.
     */
    void attachToBoundVertexArray() const {
        glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
        for (GLuint i = 0; i < kAttributeCount; ++i)
        {
            const GLuint location = kFirstAttribute + i;
            glVertexAttribPointer(location, 4, GL_FLOAT, GL_FALSE,
                                  sizeof(OrbData),
                                  reinterpret_cast<const void*>(i * sizeof(glm::vec4)));
            glEnableVertexAttribArray(location);
            glVertexAttribDivisor(location, 1); // Advance once per orb, not once per vertex
        }
        glBindBuffer(GL_ARRAY_BUFFER, 0);
    }

    /**
     * @brief Gets count of active uploaded orb instances in current frame slice.
     * @return Number of active `OrbData` elements.
     */
    int count() const { return static_cast<int>(m_activeCount); }

    /**
     * @brief Gets raw OpenGL handle for the instance buffer.
     * @return OpenGL buffer handle (`GLuint`).
     */
    GLuint handle() const { return m_vbo; }

private:
    GLuint      m_vbo = 0;         ///< OpenGL instance vertex buffer handle.
    std::size_t m_capacity = 0;    ///< Maximum capacity in `OrbData` element units.
    std::size_t m_activeCount = 0; ///< Number of valid elements uploaded for current frame.
};
