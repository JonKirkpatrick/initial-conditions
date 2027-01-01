#pragma once

/**
 * @file Camera.h
 * @brief Camera transformations, projection matrix routines, and 3D coordinate mapping.
 * 
 * Provides vector and matrix transformation functions for converting between World, 
 * Camera, and Screen spaces, computing view/projection matrices, and directional
 * basis vectors.
 */

#include <SFML/System/Vector2.hpp>
#include <SFML/System/Vector3.hpp>
#include <array>
#include <vector>
#include <memory>

struct CTransform3D;
struct CCamera;

namespace Camera
{
    /**
     * @brief How a camera sees while nothing special happens.
     */
    struct Lens
    {
        float nearPlane; ///< Metres.
        float fovY;      ///< Radians.
    };

    /**
     * @brief Transforms a point from camera local space back into 3D world space.
     * @param camera 3D camera local position.
     * @param transform 3D transform of the camera entity.
     * @return 3D world space position.
     */
    sf::Vector3f cameraToWorld(const sf::Vector3f& camera, const CTransform3D& transform);

    /**
     * @brief Gets the camera's true forward direction vector in 3D world space.
     * @param cameraTransform 3D transform of the camera entity.
     * @return Normalized 3D forward direction vector.
     */
    sf::Vector3f getForward(const CTransform3D& cameraTransform);

    /**
     * @brief Gets the camera's right direction vector in 3D world space.
     * @param cameraTransform 3D transform of the camera entity.
     * @return Normalized 3D right direction vector.
     */
    sf::Vector3f getRight(const CTransform3D& cameraTransform);

    /**
     * @brief Gets the camera's up direction vector in 3D world space.
     * @param cameraTransform 3D transform of the camera entity.
     * @return Normalized 3D up direction vector.
     */
    sf::Vector3f getUp(const CTransform3D& cameraTransform);

    /**
     * @brief Normalizes a 3D vector to unit length.
     * @param v Input 3D vector.
     * @return Unit-length 3D vector.
     */
    sf::Vector3f normalize(const sf::Vector3f& v);

    /**
     * @brief Generates a 3x3 rotation matrix for world-to-camera coordinate transformation.
     * @param t 3D camera transform.
     * @return 3x3 array containing row-major rotation values.
     */
    std::array<std::array<float, 3>, 3> getWorldToCamMatrix(const CTransform3D& t);

    /**
     * @brief Generates a 4x4 View matrix from camera position and orientation.
     * @param t 3D camera transform.
     * @return Flat column-major array of 16 float matrix elements.
     */
    std::array<float, 16> getViewMatrix(const CTransform3D& t);

    /**
     * @brief Generates a 4x4 perspective Projection matrix from camera parameters.
     * @param c Camera projection component.
     * @return Flat column-major array of 16 float matrix elements.
     */
    std::array<float, 16> getProjectionMatrix(const CCamera& c);

}