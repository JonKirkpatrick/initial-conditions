#include "renderer/TerrainPass.h"
#include "core/Assets.h"
#include "core/ToGlm.h"
#include "core/WorldCoordinates.hpp"
#include "environment/TerrainStreamer.h"
#include "renderer/Camera.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <array>
#include <glm/gtc/type_ptr.hpp>

/// Whether to draw the terrain's depth first so that hidden pixels are never shaded.
/// Apple GPUs already skip hidden pixels in hardware, so there it only adds geometry work.
#ifdef __APPLE__
static constexpr bool terrainDepthPrePass = false;
#else
static constexpr bool terrainDepthPrePass = true;
#endif

TerrainPass::TerrainPass()
    : m_terrainProgram(Assets::Instance().getGLProgram("Terrain")),
      m_terrainDepthProgram(Assets::Instance().getGLProgram("TerrainDepth")),
      m_terrainPatches(std::make_unique<TerrainPatches>())
{
}

void TerrainPass::render(const CTransform3D& camTransform, const CCamera& camData, TerrainStreamer& terrain,
                         float seaLevel, const CoverKinds& cover, const HexGrid& grid)
{
    sf::Vector2f gridOrigin = terrain.getVisibleGridWorldOrigin();
    constexpr float kTileWorldSize =
        WorldCoordinates::Square::kTexelSizeM * WorldCoordinates::Square::kTileResolution;

    const glm::mat4 viewProj =
        glm::make_mat4(Camera::getProjectionMatrix(camData).data()) *
        glm::make_mat4(Camera::getViewMatrix(camTransform).data());
    m_terrainPatches->select(terrain, viewProj,
                             toGLMVec3(camTransform.pos), 0);

    if (terrainDepthPrePass)
    {
        // =========================================================================
        // PASS 1: LIGHTWEIGHT DEPTH PRE-PASS
        // =========================================================================
        Uniforms::useProgram(m_terrainDepthProgram);

        // Height Map Array required for vertex displacement
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D_ARRAY, terrain.getOrUploadArrayTexture());
        glUniform1i(Uniforms::SharedTerrain::TerrainHeightArray, 0);

        // Terrain Streaming Uniforms
        glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin, gridOrigin.x, gridOrigin.y);
        glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, kTileWorldSize);
        glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81,
                    terrain.getActiveSliceUniforms().data());

        // Disable G-Buffer color writes, enable depth write
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        glDepthMask(GL_TRUE);
        glDepthFunc(GL_LEQUAL);

        m_terrainPatches->draw();
    }

    // =========================================================================
    // PASS 2: FULL SHADING / G-BUFFER FILL
    // =========================================================================
    Uniforms::useProgram(m_terrainProgram);

    // 1. Bind Texture Arrays
    // Unit 0: Height Map Array
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, terrain.getOrUploadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainHeightArray, 0);

    // Unit 1: Diffuse Splat Array
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Assets::Instance().getTerrainDiffuseArray());
    glUniform1i(Uniforms::Terrain::TerrainDiffuseArray, 1);

    // Unit 2: Normal Splat Array
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D_ARRAY, Assets::Instance().getTerrainNormalArray());
    glUniform1i(Uniforms::Terrain::TerrainNormalArray, 2);

    // Unit 3: Roads
    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D_ARRAY, terrain.getOrUploadRoadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainRoadArray, 3);

    // Unit 4: Lakes and rivers
    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D_ARRAY, terrain.getOrUploadWaterArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainWaterArray, 4);

    // Unit 5: What covers the land
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_2D_ARRAY, terrain.getOrUploadCoverArrayTexture());
    glUniform1i(Uniforms::Terrain::TerrainCoverArray, 5);
    std::array<glm::vec4, std::tuple_size_v<CoverKinds>> looks;
    std::ranges::transform(cover, looks.begin(), [](const CoverKind& kind) { return glm::vec4(kind.tint, kind.bare); });
    glUniform4fv(Uniforms::Terrain::CoverLooks, static_cast<GLsizei>(looks.size()), glm::value_ptr(looks[0]));

    // 2. Terrain Streaming Uniforms
    glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin, gridOrigin.x, gridOrigin.y);
    glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, kTileWorldSize);
    glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81,
                terrain.getActiveSliceUniforms().data());

    // 3. Structural & Geometry Tweak Uniforms
    glUniform1f(Uniforms::Terrain::SeaLevel, seaLevel);

    // 4. Cursor & Selection Grid Uniforms
    glUniform1i(Uniforms::Terrain::CursorMode, static_cast<int>(grid.isCursor));
    glUniform1f(Uniforms::Terrain::HexSize, grid.size);
    glUniform2f(Uniforms::Terrain::HoveredHex, static_cast<float>(grid.hovered.x), static_cast<float>(grid.hovered.y));
    glUniform3f(Uniforms::Terrain::GridColour, grid.colour.r / 255.f, grid.colour.g / 255.f, grid.colour.b / 255.f);
    glUniform1i(Uniforms::Terrain::DrawHexGrid, static_cast<int>(grid.isDrawn));

    // Enable G-Buffer writes. After a pre-pass the depth buffer is already final.
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(terrainDepthPrePass ? GL_FALSE : GL_TRUE);
    glDepthFunc(GL_LEQUAL);

    m_terrainPatches->draw();

    // =========================================================================
    // Cleanup / Restore Render State
    // =========================================================================
    glDepthMask(GL_TRUE);      // Restore default depth writing state
    glDepthFunc(GL_LEQUAL);    // Restore default depth test function

    glActiveTexture(GL_TEXTURE5); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE4); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE3); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE1); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE0); glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    Uniforms::useProgram(0);
}
