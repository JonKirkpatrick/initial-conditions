#include "renderer/Camera.h"
#include "ecs/ComponentTypes.hpp"
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>


namespace Camera {

    sf::Vector3f cameraToWorld(const sf::Vector3f& v, const CTransform3D& t) {
        glm::vec3 localVec(v.x, v.y, v.z);
        glm::vec3 worldVec = t.orientation() * localVec;
        
        return sf::Vector3f(worldVec.x, worldVec.y, worldVec.z);
    }

    sf::Vector3f getForward(const CTransform3D& t) {
        return t.forward();
    }

    sf::Vector3f getRight(const CTransform3D& t) {
        return t.right();
    }

    sf::Vector3f getUp(const CTransform3D& t) {
        return t.up();
    }

    sf::Vector3f normalize(const sf::Vector3f& v) {
        float m = std::sqrt(v.x*v.x + v.y*v.y + v.z*v.z);
        if (m <= 1e-6f) return v;
        return v / m;
    }

    std::array<std::array<float, 3>, 3> getWorldToCamMatrix(const CTransform3D& t) {
        std::array<std::array<float,3>,3> m{};
        m[0] = { t.right().x,   t.up().x,   -t.forward().x };
        m[1] = { t.right().y,   t.up().y,   -t.forward().y };
        m[2] = { t.right().z,   t.up().z,   -t.forward().z };
        return m;
    }

    std::array<float, 16> getViewMatrix(const CTransform3D& t) {
        auto rot = getWorldToCamMatrix(t);

        double tx = -(double(rot[0][0]) * t.pos.x + double(rot[1][0]) * t.pos.y + double(rot[2][0]) * t.pos.z);
        double ty = -(double(rot[0][1]) * t.pos.x + double(rot[1][1]) * t.pos.y + double(rot[2][1]) * t.pos.z);
        double tz = -(double(rot[0][2]) * t.pos.x + double(rot[1][2]) * t.pos.y + double(rot[2][2]) * t.pos.z);

        return {
            rot[0][0], rot[0][1], rot[0][2], 0.f,
            rot[1][0], rot[1][1], rot[1][2], 0.f,
            rot[2][0], rot[2][1], rot[2][2], 0.f,
            float(tx),        float(ty),        float(tz),        1.f
        };
    }

    std::array<float, 16> getProjectionMatrix(const CCamera& c) {
        float f     = 1.0f / std::tan(c.fovY * 0.5f);
        float zNear = c.nearPlane;
        float zFar  = c.farPlane;
        
        float zRange = zNear - zFar; 

        return {
            f / c.aspectRatio, 0.f,  0.f,  0.f,
            0.f,               f,  0.f,  0.f,
            0.f,               0.f,  zFar / zRange,  -1.f,
            0.f,               0.f,  (zNear * zFar) / zRange, 0.f
        };
    }

} // namespace Camera
