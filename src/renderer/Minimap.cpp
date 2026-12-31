#include "renderer/Minimap.h"
#include "core/Assets.h"
#include "core/WorldCoordinates.hpp"
#include "environment/TerrainStreamer.h"
#include "ui/Renderer2D.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <cmath>
#include <iostream>

Minimap::Minimap()
    : m_minimapProgram(Assets::Instance().getGLProgram("MiniMap"))
{
    initMinimapTarget();
}

Minimap::~Minimap()
{
    glDeleteFramebuffers(1, &m_minimapFBO);
    glDeleteTextures(1, &m_minimapTexture);
}

void Minimap::initMinimapTarget()
{
    glGenTextures(1, &m_minimapTexture);
    glBindTexture(GL_TEXTURE_2D, m_minimapTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, m_minimapTextureSize, m_minimapTextureSize, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &m_minimapFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_minimapFBO);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_minimapTexture, 0);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
        std::cerr << "Minimap FBO incomplete!" << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Minimap::render(const sf::Vector3f& playerPos, sf::Vector2f homeLocationXZ, float seaLevel, float maxHeight,
                     TerrainStreamer& terrain, Renderer2D& renderer, GLuint fullscreenVAO)
{
    const float texSize  = static_cast<float>(m_minimapTextureSize);  // 256
    const float center   = texSize * 0.5f;
    const float worldRadius = 2560.f;

    glBindFramebuffer(GL_FRAMEBUFFER, m_minimapFBO);
    glViewport(0, 0, m_minimapTextureSize, m_minimapTextureSize);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT);

    Uniforms::useProgram(m_minimapProgram);

    // Uniforms
    glUniform2f(Uniforms::MiniMap::PlayerXZ, playerPos.x, playerPos.z);
    glUniform1f(Uniforms::MiniMap::WorldRadius, worldRadius);
    glUniform1f(Uniforms::MiniMap::SeaLevel, seaLevel);
    glUniform1f(Uniforms::SharedTerrain::HeightMax, maxHeight);

    // Bind the terrain height array texture safely to texture unit 0
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, terrain.getOrUploadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainHeightArray, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, terrain.getOrUploadWaterArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainWaterArray, 1);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D_ARRAY, terrain.getOrUploadRoadArrayTexture());
    glUniform1i(Uniforms::SharedTerrain::TerrainRoadArray, 2);

    sf::Vector2f gridOrigin = terrain.getVisibleGridWorldOrigin();
    glUniform2f(Uniforms::SharedTerrain::TerrainGridWorldOrigin, gridOrigin.x, gridOrigin.y);

    constexpr float kTileWorldSize =
        WorldCoordinates::Square::kTexelSizeM * WorldCoordinates::Square::kTileResolution;
    glUniform1f(Uniforms::SharedTerrain::TerrainTileWorldSize, kTileWorldSize);

    glUniform1iv(Uniforms::SharedTerrain::TerrainSliceValid, 81, terrain.getActiveSliceUniforms().data());

    // Draw fullscreen triangle using the zero-attribute VAO trick
    glBindVertexArray(fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    // Unbind shader and textures to clean up raw GL states
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    Uniforms::useProgram(0);

    // Home marker, clamped to the edge of the map
    sf::Vector2f delta = homeLocationXZ - sf::Vector2f(playerPos.x, playerPos.z);
    float dist = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    const float circleRadiusPx = center - 2.f;
    const float homeMarkerRadius = 5.5f;
    const float maxMarkerDist = std::max(0.f, circleRadiusPx - homeMarkerRadius - 1.f);
    const float worldToPixel = circleRadiusPx / worldRadius;

    if (dist > 0.0001f)
    {
        sf::Vector2f homePx = sf::Vector2f(center, center) + delta * worldToPixel;
        sf::Vector2f diff = homePx - sf::Vector2f(center, center);
        float markerDist = std::sqrt(diff.x * diff.x + diff.y * diff.y);
        if (markerDist > maxMarkerDist)
        {
            sf::Vector2f dir = diff / markerDist;
            homePx = sf::Vector2f(center, center) + dir * maxMarkerDist;
        }

        sf::CircleShape homeHex(homeMarkerRadius, 6);
        homeHex.setOrigin({homeMarkerRadius, homeMarkerRadius});
        homeHex.setPosition(homePx);
        homeHex.setFillColor(sf::Color(245, 225, 98, 255));
        homeHex.setOutlineThickness(1.f);
        homeHex.setOutlineColor(sf::Color(88, 70, 24, 240));
        
        renderer.begin({m_minimapTextureSize, m_minimapTextureSize});
        renderer.draw(homeHex);
        renderer.end();
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
