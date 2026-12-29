#include "renderer/ShadowMaps.h"
#include "core/Assets.h"
#include "core/ToGlm.h"
#include "core/WorldCoordinates.hpp"
#include "environment/TerrainStreamer.h"
#include "renderer/ShaderLocations.h"
#include "renderer/TerrainPatches.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

ShadowMaps::ShadowMaps()
    : m_terrainShadowProgram(Assets::Instance().getGLProgram("TerrainShadow"))
{
    initializeShadowMap(m_shadowMapSize);
}

ShadowMaps::~ShadowMaps()
{
    destroyShadowMap();
}

void ShadowMaps::initializeShadowMap(unsigned int size) 
{
    m_shadowMapSize = size;

    glGenTextures(1, &m_shadowDepthTexArray);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_shadowDepthTexArray);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_DEPTH_COMPONENT32F,
                 size, size, NUM_CASCADES, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);

    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float borderColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_BORDER_COLOR, borderColor);

    glGenFramebuffers(1, &m_shadowFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFBO);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ShadowMaps::destroyShadowMap() 
{
    if (m_shadowFBO) {
        glDeleteFramebuffers(1, &m_shadowFBO);
        glDeleteTextures(1, &m_shadowDepthTexArray);
        m_shadowFBO = 0;
        m_shadowDepthTexArray = 0;
    }
}

void ShadowMaps::fitCascade(int cascade, const CTransform3D& camTransform, const CCamera& camData, const glm::vec3& sunDirection)
{
    const glm::dvec3 eye(camTransform.pos.x, camTransform.pos.y, camTransform.pos.z);
    const glm::dvec3 forward(toGLMVec3(camTransform.forward()));

    // The smallest sphere around the view as far as the cascade's end. Its size depends only on the
    // lens. Were it to change with the camera, so would the texels, and shadow edges would crawl.
    // The far cascade is centred on the camera instead, so that turning round does not move it.
    const bool   isFar   = cascade == FAR_CASCADE;
    const double end     = CASCADE_ENDS[cascade];
    const double tangent = std::tan(camData.fovY * 0.5);
    const double corner  = tangent * tangent * (1.0 + double(camData.aspectRatio) * camData.aspectRatio);
    const double ahead   = isFar ? 0.0 : end * std::min(1.0, 0.5 * (1.0 + corner));
    const double toEdge  = std::sqrt((end - ahead) * (end - ahead) + corner * end * end);

    constexpr double SPARE_TEXELS = 4.0; // On each side, for the filter and for snapping
    const double radius = (isFar ? end : std::max(toEdge, ahead)) * (1.0 + 2.0 * SPARE_TEXELS / m_shadowMapSize);
    const double texel  = radius * 2.0 / m_shadowMapSize;

    // Rows are the light's right, up and backward directions. Doubles, as world coordinates are large
    const glm::dvec3 away  = -glm::dvec3(sunDirection);
    const glm::dvec3 hint  = std::abs(away.y) > 0.99 ? glm::dvec3(0.0, 0.0, 1.0) : glm::dvec3(0.0, 1.0, 0.0);
    const glm::dvec3 right = glm::normalize(glm::cross(away, hint));
    const glm::dmat3 toLight = glm::transpose(glm::dmat3(right, glm::cross(right, away), -away));

    // Moving in whole texels keeps the texels in the same places on the ground. The far cascade
    // moves in larger steps, so that it seldom has to be drawn again
    constexpr double FAR_STEP = 64.0; // Texels
    const double step = isFar ? texel * FAR_STEP : texel;
    const glm::dvec3 centre = glm::floor(toLight * (eye + forward * ahead) / step) * step;

    // Reaches far towards the sun, so that hills there still cast their shadows
    const double towardsSun = isFar ? 4000.0 : 2000.0;
    const double depthRange = radius * 2.0 + towardsSun;

    // From positions relative to the camera, as floats are too coarse for world coordinates
    const glm::dvec3 eyeOffset = toLight * eye - centre;
    const glm::dvec3 scale(1.0 / radius, 1.0 / radius, -2.0 / depthRange);
    glm::dmat4 lightViewProj(glm::dmat3(glm::scale(glm::dmat4(1.0), scale)) * toLight);
    lightViewProj[3] = glm::dvec4(eyeOffset * scale, 1.0);
    lightViewProj[3].z += (radius + towardsSun) * 2.0 / depthRange - 1.0;

    m_lightViewProjCascades[cascade] = glm::mat4(lightViewProj);
    m_cascadeCentres[cascade]        = centre;
    m_texelWorldSize[cascade]        = static_cast<float>(texel);
}

void ShadowMaps::render(const CTransform3D& camTransform, const CCamera& camData, const glm::vec3& sunDirection,
                        TerrainStreamer& terrain, TerrainPatches& terrainPatches, const std::function<void(int)>& drawCasters)
{
    // 1. Setup Render State for Shadow Maps
    Uniforms::useProgram(m_terrainShadowProgram);
    glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFBO);
    glViewport(0, 0, m_shadowMapSize, m_shadowMapSize);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glCullFace(GL_BACK);

    sf::Vector2f gridOrigin = terrain.getVisibleGridWorldOrigin();
    glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin,
                gridOrigin.x, gridOrigin.y);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, terrain.getOrUploadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainHeightArray, 0);

    constexpr float kTileWorldSize =
        WorldCoordinates::Square::kTexelSizeM * WorldCoordinates::Square::kTileResolution;
    glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, kTileWorldSize);

    glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81,
                terrain.getActiveSliceUniforms().data());

    const glm::vec3 cameraPos = toGLMVec3(camTransform.pos);
    const glm::dmat4 relativeToCamera = glm::translate(glm::dmat4(1.0), -glm::dvec3(cameraPos));

    for (int cascade = 0; cascade < NUM_CASCADES; ++cascade) {
        fitCascade(cascade, camTransform, camData, sunDirection);
        if (cascade == FAR_CASCADE)
        {
            const FarShadowSource source{ m_cascadeCentres[cascade], sunDirection, gridOrigin,
                                          terrain.getActiveSliceUniforms() };
            if (source == m_farShadowSource) continue;
            m_farShadowSource = source;
        }

        // Target the specific layer array slice on the FBO
        glFramebufferTextureLayer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT,
                                   m_shadowDepthTexArray, 0, cascade);
        glClear(GL_DEPTH_BUFFER_BIT);

        // --- 1. TERRAIN SHADOWS ---
        Uniforms::useProgram(m_terrainShadowProgram);
        glDisable(GL_CULL_FACE);
        glUniformMatrix4fv(Uniforms::ShadowPass::LightViewProj,
                           1, GL_FALSE, &m_lightViewProjCascades[cascade][0][0]);
        
        const int finestLevel = cascade < NUM_FINE_SHADOW_CASCADES ? 0 : 1;
        const glm::mat4 fromWorld(glm::dmat4(m_lightViewProjCascades[cascade]) * relativeToCamera);
        terrainPatches.select(terrain, fromWorld, cameraPos, finestLevel);
        terrainPatches.draw();

        // --- 2. EVERYTHING ELSE ---
        if (cascade != FAR_CASCADE) drawCasters(cascade);
    }

    // 2. Reset Global Pipeline State
    Uniforms::useProgram(0);
    glDisable(GL_CULL_FACE);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ShadowMaps::bind(int unit) const
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D_ARRAY, m_shadowDepthTexArray);
    glUniform1i(Uniforms::Shadows::ShadowMapArray, unit);

    glUniformMatrix4fv(Uniforms::Shadows::LightViewProj, NUM_CASCADES, GL_FALSE, &m_lightViewProjCascades[0][0][0]);
    glUniform1fv(Uniforms::Shadows::TexelWorldSize, NUM_CASCADES, m_texelWorldSize);
    glUniform1fv(Uniforms::Shadows::CascadeSplitDepths, NUM_CASCADES, CASCADE_ENDS);
}
