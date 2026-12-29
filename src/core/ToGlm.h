/**
 * @file ToGlm.h
 * @brief From the vectors of SFML to those of GLM.
 */

#pragma once

#include <SFML/Graphics/Glsl.hpp>
#include <SFML/System/Vector3.hpp>
#include <glm/glm.hpp>

inline glm::vec3 toGLMVec3(const sf::Vector3f& v) 
{
    return glm::vec3(v.x, v.y, v.z);
}

inline glm::vec4 toGLMVec4(const sf::Glsl::Vec4& v) 
{
    return glm::vec4(v.x, v.y, v.z, v.w);
}
