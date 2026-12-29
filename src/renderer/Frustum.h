/**
 * @file Frustum.h
 * @brief View volume planes for skipping geometry that cannot be seen.
 */

#pragma once

#include <array>
#include <glm/glm.hpp>

/**
 * @brief The six planes of a camera or light view volume, in world space.
 */
class Frustum
{
public:

    /** @brief Extracts the planes from a combined view-projection matrix. */
    explicit Frustum(const glm::mat4& viewProj)
    {
        const glm::mat4 rows = glm::transpose(viewProj);
        for (int axis = 0; axis < 3; ++axis)
        {
            m_planes[axis * 2]     = rows[3] + rows[axis];
            m_planes[axis * 2 + 1] = rows[3] - rows[axis];
        }
    }

    /**
     * @brief Tests an axis-aligned box.
     * @return `false` only if the box is certainly outside. Boxes near a corner of the
     *         volume can return `true` without being visible.
     */
    bool mayContain(const glm::vec3& boxMin, const glm::vec3& boxMax) const
    {
        for (const glm::vec4& plane : m_planes)
        {
            // The box corner furthest along the plane's inward normal.
            const glm::vec3 corner(plane.x >= 0.f ? boxMax.x : boxMin.x,
                                   plane.y >= 0.f ? boxMax.y : boxMin.y,
                                   plane.z >= 0.f ? boxMax.z : boxMin.z);
            if (glm::dot(glm::vec3(plane), corner) + plane.w < 0.f) { return false; }
        }
        return true;
    }

    /** @brief Whether an axis-aligned box lies inside with all of its corners. */
    bool contains(const glm::vec3& boxMin, const glm::vec3& boxMax) const
    {
        for (const glm::vec4& plane : m_planes)
        {
            const glm::vec3 corner(plane.x >= 0.f ? boxMin.x : boxMax.x,
                                   plane.y >= 0.f ? boxMin.y : boxMax.y,
                                   plane.z >= 0.f ? boxMin.z : boxMax.z);
            if (glm::dot(glm::vec3(plane), corner) + plane.w < 0.f) { return false; }
        }
        return true;
    }

private:
    std::array<glm::vec4, 6> m_planes; ///< Inward normal in xyz, offset in w.
};
