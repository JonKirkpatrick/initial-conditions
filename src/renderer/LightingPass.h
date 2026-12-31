/**
 * @file LightingPass.h
 * @brief Lights what the G-buffer holds: sun, sky, shadows, haze and the headlamp.
 */

#pragma once

#include "environment/SmallLights.h"

#include <GL/glew.h>
#include <SFML/System/Vector2.hpp>
#include <cstddef>
#include <glm/glm.hpp>
#include <vector>

class Clouds;
class GBuffer;
class ShadowMaps;

/** @brief A lamp that someone carries. */
struct Lamp
{
    float     intensity = 0.0f;
    float     range     = 0.0f; ///< Metres.
    bool      isOn      = false;
    glm::vec3 position{0.0f};
    float     glow      = 0.0f; ///< How much it also shines to all sides.
    glm::vec3 beam{0.0f, 0.0f, -1.0f}; ///< The way it points.
    float     eyeShine  = 1.0f; ///< How strongly the eyes of animals shine back at it.
};

/**
 * @brief Draws the lit world over the sky, in the window.
 *
 * It also leaves the depth of the world in the window, which the sea relies on.
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class LightingPass
{
public:
    static constexpr std::size_t MOST_LIGHTS = 8, MOST_BLOCKERS = 8; ///< Must match lighting.frag.

    LightingPass();
    ~LightingPass();

    LightingPass(const LightingPass&) = delete;
    LightingPass& operator=(const LightingPass&) = delete;

    /**
     * @param ambientOcclusion Texture of how open each pixel is to the sky.
     * @param lights Fires and the like. No more than MOST_LIGHTS count, the first ones.
     * @param blockers What throws a shadow in the light of the first one. No more than MOST_BLOCKERS count.
     * @param underwaterEye For common/underwater.glsl.
     */
    void render(sf::Vector2u windowSize, const GBuffer& gBuffer, const ShadowMaps& shadowMaps, GLuint ambientOcclusion,
                const Clouds& clouds, const glm::vec4& underwaterEye, const glm::vec3& nightAmbientFloor, const Lamp& lamp,
                const std::vector<PointLight>& lights, const std::vector<LightBlocker>& blockers);

private:
    GLuint              m_lightingProgram;                          ///< Shader program for deferred lighting accumulation.
    GLuint              m_lightingVAO                               = 0;    ///< Screen quad VAO for deferred lighting pass.
    GLuint              m_lightingVBO                               = 0;    ///< Screen quad VBO for deferred lighting pass.
};
