#include "renderer/OceanPass.h"
#include "core/Assets.h"
#include "core/ToGlm.h"
#include "core/WorldCoordinates.hpp"
#include "environment/TerrainStreamer.h"
#include "renderer/Camera.h"
#include "renderer/Clouds.h"
#include "renderer/ShaderLocations.h"
#include "renderer/ShadowMaps.h"
#include "renderer/Splashes.h"
#include "renderer/WaterSurface.h"

#include <glm/gtc/type_ptr.hpp>

OceanPass::OceanPass()
    : m_oceanProgram(Assets::Instance().getGLProgram("Ocean")),
      m_seaPatches(std::make_unique<SeaPatches>())
{
}

void OceanPass::begin(const Inputs& scene)
{
    glGetIntegerv(GL_POLYGON_MODE, m_previousPolygonMode);

    // The window's own depth buffer holds the land by now, and waves hide what is behind them
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);

    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

    Uniforms::useProgram(m_oceanProgram);
    
    glUniform1f(Uniforms::Ocean::SeaLevel, scene.seaLevel);
    glUniform4fv(Uniforms::Underwater::Eye, 1, &scene.underwaterEye[0]);
    glUniform4fv(Uniforms::Ocean::Cabins, CABINS * 2, &scene.cabins[0].x);

    // =========================================================================
    // Bind Textures for Ocean Pass
    // =========================================================================

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, scene.depth);
    glUniform1i(Uniforms::GBuffer::GDepthTex, 0);

    scene.shadowMaps.bind(1);
    scene.water.bind(2, 3, 8);
    scene.clouds.bind(4, 5);
    scene.splashes.bind(7);

    const sf::Vector2f gridOrigin = scene.terrain.getVisibleGridWorldOrigin();
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D_ARRAY, scene.terrain.getOrUploadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainHeightArray, 6);
    glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin, gridOrigin.x, gridOrigin.y);
    glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, static_cast<float>(WorldCoordinates::Square::kTileResolution) * WorldCoordinates::Square::kTexelSizeM);
    glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81, scene.terrain.getActiveSliceUniforms().data());

    glUniform3fv(Uniforms::Ocean::NightAmbientFloor, 1, &scene.nightAmbientFloor[0]);

    m_cullWasEnabled = glIsEnabled(GL_CULL_FACE);
    glDisable(GL_CULL_FACE);

    const glm::mat4 viewProj = glm::make_mat4(Camera::getProjectionMatrix(scene.camData).data()) *
        glm::make_mat4(Camera::getViewMatrix(scene.camTransform).data());
    m_seaPatches->select(viewProj, toGLMVec3(scene.camTransform.pos), scene.seaLevel);
    m_seaPatches->draw();
}

void OceanPass::end()
{
    // ==================== CLEANUP ====================
    glBindVertexArray(0);
    Uniforms::useProgram(0);
    if (m_cullWasEnabled) {
        glEnable(GL_CULL_FACE);
    }
    
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    for (const int unit : { 2, 3, 4, 5, 7, 8 }) {
        glActiveTexture(GL_TEXTURE0 + unit);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    
    // Core profiles only accept GL_FRONT_AND_BACK here
    glPolygonMode(GL_FRONT_AND_BACK, m_previousPolygonMode[0]);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}
