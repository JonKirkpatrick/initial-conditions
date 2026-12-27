/**
 * @file OrbFancyUBO.h
 * @brief Uniform Buffer Object (UBO) holding the shapes and surfaces of the "orb fancy" characters.
 * 
 * An orb fancy is a body ellipsoid, one extra ellipsoid (hair, cap, wings...) and two spherical eyes.
 * Each character is one table entry, loaded from orb_fancy.json.
 * 
 * Shapes use the character's local axes, x = forward, y = left, z = up, in units of the orb radius.
 */

#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <iostream>
#include <vector>
#include <GL/glew.h>
#include <glm/glm.hpp>

/**
 * @brief Packed 144-byte character description. Must match OrbFancyShape in ubos/orbFancy.glsl.
 */
struct OrbFancyShape {
    glm::vec4 bodyScaleAndEyeRadius;     ///< XYZ body semi-axes + W eye radius.
    glm::vec4 eyeCentreAndSpecies;       ///< XYZ left eye centre (the right eye mirrors Y) + W species table index.
    glm::vec4 partCentreAndPitch;        ///< XYZ extra ellipsoid centre + W rotation about the left axis in radians.
    glm::vec4 partScale;                 ///< XYZ extra ellipsoid semi-axes + W reserved.
    glm::vec4 boundsCentre;              ///< XYZ centre of the local bounding box + W radius of a sphere at the origin enclosing it.
    glm::vec4 boundsHalfSize;            ///< XYZ half size of the local bounding box + W reserved.
    glm::vec4 bodyColour;                ///< RGB body colour, multiplied with its texture + W reserved.
    glm::vec4 partColour;                ///< RGB extra ellipsoid colour, multiplied with its texture + W reserved.
    glm::vec4 textureLayers;             ///< Body diffuse, body normal, part diffuse, part normal layers, -1 for none.

    /// Fits the bounding box around the body, the extra ellipsoid and both eyes.
    void computeBounds()
    {
        const glm::vec3 body(bodyScaleAndEyeRadius);
        glm::vec3 lo = -body, hi = body;

        // Half extents of the ellipsoid after rotating it about the y axis
        const float c = std::cos(partCentreAndPitch.w), s = std::sin(partCentreAndPitch.w);
        const glm::vec3 part(std::hypot(c * partScale.x, s * partScale.z),
                             partScale.y,
                             std::hypot(s * partScale.x, c * partScale.z));
        lo = glm::min(lo, glm::vec3(partCentreAndPitch) - part);
        hi = glm::max(hi, glm::vec3(partCentreAndPitch) + part);

        const glm::vec3 eye(eyeCentreAndSpecies);
        const glm::vec3 eyeRadius(bodyScaleAndEyeRadius.w);
        for (const glm::vec3& centre : { eye, glm::vec3(eye.x, -eye.y, eye.z) })
        {
            lo = glm::min(lo, centre - eyeRadius);
            hi = glm::max(hi, centre + eyeRadius);
        }

        const glm::vec3 furthest = glm::max(glm::abs(lo), glm::abs(hi));
        boundsCentre   = glm::vec4((lo + hi) * 0.5f, glm::length(furthest));
        boundsHalfSize = glm::vec4((hi - lo) * 0.5f, 0.0f);
    }
};
static_assert(sizeof(OrbFancyShape) == 144, "OrbFancyShape must be exactly 144 bytes");

/**
 * @brief Wrapper class managing the OpenGL Uniform Buffer Object (UBO) for orb fancy characters.
 */
class OrbFancyUBO {
public:
    static constexpr GLuint      kBindingPoint = 5;  ///< Uniform block slot used in ubos/orbFancy.glsl.
    static constexpr std::size_t kMaxEntries   = 32; ///< Table size declared in the shader.

    OrbFancyUBO() { glGenBuffers(1, &m_ubo); }
    ~OrbFancyUBO() { glDeleteBuffers(1, &m_ubo); }

    OrbFancyUBO(const OrbFancyUBO&) = delete;
    OrbFancyUBO& operator=(const OrbFancyUBO&) = delete;

    /** @brief Uploads the character table. Unused entries are zero-filled. */
    void upload(const std::vector<OrbFancyShape>& shapes)
    {
        if (shapes.size() > kMaxEntries)
        {
            std::cerr << "OrbFancyUBO: " << shapes.size() << " entries exceed the limit of "
                      << kMaxEntries << "; extra entries are ignored" << std::endl;
        }
        const std::size_t count = std::min(shapes.size(), kMaxEntries);

        std::vector<OrbFancyShape> table(kMaxEntries, OrbFancyShape{});
        std::copy_n(shapes.begin(), count, table.begin());

        glBindBuffer(GL_UNIFORM_BUFFER, m_ubo);
        glBufferData(GL_UNIFORM_BUFFER, table.size() * sizeof(OrbFancyShape), table.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_UNIFORM_BUFFER, 0);
        m_count = static_cast<int>(count);
    }

    /** @brief Binds the UBO to its uniform block slot. */
    void bind() const { glBindBufferBase(GL_UNIFORM_BUFFER, kBindingPoint, m_ubo); }

    /** @brief Gets the number of characters in the table. */
    int count() const { return m_count; }

private:
    GLuint m_ubo   = 0; ///< OpenGL Uniform Buffer Object handle.
    int    m_count = 0; ///< Number of characters uploaded.
};
