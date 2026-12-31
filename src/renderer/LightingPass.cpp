#include "renderer/LightingPass.h"
#include "core/Assets.h"
#include "renderer/Clouds.h"
#include "renderer/GBuffer.h"
#include "renderer/ShaderLocations.h"
#include "renderer/ShadowMaps.h"

#include <algorithm>

LightingPass::LightingPass()
    : m_lightingProgram(Assets::Instance().getGLProgram("Lighting"))
{
    static const float quadVerts[] = {
        -1.f, -1.f,  1.f, -1.f,  1.f,  1.f,
        -1.f, -1.f,  1.f,  1.f, -1.f,  1.f,
    };
    glGenVertexArrays(1, &m_lightingVAO);
    glGenBuffers(1, &m_lightingVBO);
    glBindVertexArray(m_lightingVAO);
    glBindBuffer(GL_ARRAY_BUFFER, m_lightingVBO);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quadVerts), quadVerts, GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glEnableVertexAttribArray(0);
    glBindVertexArray(0);
}

LightingPass::~LightingPass()
{
    glDeleteVertexArrays(1, &m_lightingVAO);
    glDeleteBuffers(1, &m_lightingVBO);
}

void LightingPass::render(sf::Vector2u windowSize, const GBuffer& gBuffer, const ShadowMaps& shadowMaps, GLuint ambientOcclusion,
                          const Clouds& clouds, const glm::vec4& underwaterEye, const glm::vec3& nightAmbientFloor, const Lamp& lamp,
                          const std::vector<PointLight>& lights, const std::vector<LightBlocker>& blockers)
{
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, windowSize.x, windowSize.y);
    glEnable(GL_DEPTH_TEST); // Only to write it, for the sea
    glDepthFunc(GL_ALWAYS);
    glDepthMask(GL_TRUE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);

    Uniforms::useProgram(m_lightingProgram);

    // =========================================================================
    // Bind G-Buffer Textures to Texture Units
    // =========================================================================
    gBuffer.bind();
    shadowMaps.bind(5);

    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D, ambientOcclusion);
    glUniform1i(Uniforms::Lighting::SSAOTex, 6);

    clouds.bind(7, 8);
    glUniform4fv(Uniforms::Underwater::Eye, 1, &underwaterEye[0]);

    // =========================================================================
    // Bind Species & Material Tables
    // =========================================================================
    Assets::Instance().getSpeciesUBO().bind();
    Assets::Instance().getMaterials().bind(9);
    glUniform1i(Uniforms::Lighting::Materials, 9);

    // =========================================================================
    // Forward Player Specific Context State
    // =========================================================================
    glUniform3fv(Uniforms::Lighting::NightAmbientFloor, 1, &nightAmbientFloor[0]);
    glUniform1f(Uniforms::Lighting::HeadlampIntensity, lamp.intensity);
    glUniform1f(Uniforms::Lighting::HeadlampRange,     lamp.range);
    glUniform1f(Uniforms::Lighting::HeadlampEnabled,   lamp.isOn ? 1.0f : 0.0f);
    glUniform4f(Uniforms::Lighting::HeadlampPos, lamp.position.x, lamp.position.y, lamp.position.z, lamp.glow);
    glUniform4f(Uniforms::Lighting::HeadlampDirection, lamp.beam.x, lamp.beam.y, lamp.beam.z, lamp.eyeShine);

    // =========================================================================
    // Forward the Fires
    // =========================================================================
    static_assert(sizeof(PointLight) == 2 * sizeof(glm::vec4) && sizeof(LightBlocker) == sizeof(glm::vec4));
    const GLsizei lit = static_cast<GLsizei>(std::min(lights.size(), MOST_LIGHTS)), blocked = static_cast<GLsizei>(std::min(blockers.size(), MOST_BLOCKERS));
    glUniform1i(Uniforms::Lighting::LightCount,   lit);
    glUniform1i(Uniforms::Lighting::BlockerCount, blocked);
    if (lit > 0)     glUniform4fv(Uniforms::Lighting::Lights,   lit * 2, &lights[0].place.x);
    if (blocked > 0) glUniform4fv(Uniforms::Lighting::Blockers, blocked, &blockers[0].centre.x);

    // =========================================================================
    // Draw Fullscreen Composition Quad
    // =========================================================================
    glBindVertexArray(m_lightingVAO);
    glDrawArrays(GL_TRIANGLES, 0, 6);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_DEPTH_TEST);

    // ==================== CLEANUP ====================
    glBindVertexArray(0);
    Uniforms::useProgram(0);
    
    for (int i = 0; i < 9; ++i) {
        glActiveTexture(GL_TEXTURE0 + i);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    
    glActiveTexture(GL_TEXTURE0); 
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
