#include "renderer/TerrainPatches.h"

#include "core/WorldCoordinates.hpp"
#include "environment/TerrainStreamer.h"
#include "renderer/Frustum.h"

#include <algorithm>
#include <cstddef>

namespace WCS = WorldCoordinates::Square;

static_assert(TerrainPatches::kQuadsPerSide * TerrainStreamer::kHeightRangesPerTile == WCS::kTileResolution,
              "A full-detail patch must cover exactly one height range");

TerrainPatches::TerrainPatches()
{
    constexpr int kVerticesPerSide = kQuadsPerSide + 1;

    std::vector<glm::vec2> vertices;
    vertices.reserve(kVerticesPerSide * kVerticesPerSide);
    for (int row = 0; row < kVerticesPerSide; ++row)
    {
        for (int col = 0; col < kVerticesPerSide; ++col)
        {
            vertices.emplace_back(col, row);
        }
    }

    std::vector<GLushort> indices;
    indices.reserve(kQuadsPerSide * kQuadsPerSide * 6);
    for (int row = 0; row < kQuadsPerSide; ++row)
    {
        for (int col = 0; col < kQuadsPerSide; ++col)
        {
            const auto topLeft     = static_cast<GLushort>(row * kVerticesPerSide + col);
            const auto topRight    = static_cast<GLushort>(topLeft + 1);
            const auto bottomLeft  = static_cast<GLushort>(topLeft + kVerticesPerSide);
            const auto bottomRight = static_cast<GLushort>(bottomLeft + 1);
            indices.insert(indices.end(), {topLeft, bottomLeft, topRight, topRight, bottomLeft, bottomRight});
        }
    }
    m_indexCount = static_cast<GLsizei>(indices.size());

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vertexBuffer);
    glGenBuffers(1, &m_indexBuffer);
    glGenBuffers(1, &m_instanceBuffer);

    glBindVertexArray(m_vao);

    glBindBuffer(GL_ARRAY_BUFFER, m_vertexBuffer);
    glBufferData(GL_ARRAY_BUFFER, vertices.size() * sizeof(glm::vec2), vertices.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, sizeof(glm::vec2), nullptr);
    glEnableVertexAttribArray(0);

    glBindBuffer(GL_ARRAY_BUFFER, m_instanceBuffer);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Instance), nullptr);
    glEnableVertexAttribArray(1);
    glVertexAttribDivisor(1, 1);

    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_indexBuffer);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(GLushort), indices.data(), GL_STATIC_DRAW);

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

TerrainPatches::~TerrainPatches()
{
    glDeleteVertexArrays(1, &m_vao);
    glDeleteBuffers(1, &m_vertexBuffer);
    glDeleteBuffers(1, &m_indexBuffer);
    glDeleteBuffers(1, &m_instanceBuffer);
}

void TerrainPatches::select(const TerrainStreamer& streamer, const glm::mat4& viewProj, int stride)
{
    constexpr int kRangesPerSide = WCS::kVisibleGridDim * TerrainStreamer::kHeightRangesPerTile;

    const Frustum frustum(viewProj);
    const sf::Vector2f gridOrigin = streamer.getVisibleGridWorldOrigin();

    m_instances.clear();
    for (int row = 0; row < kRangesPerSide; row += stride)
    {
        for (int col = 0; col < kRangesPerSide; col += stride)
        {
            // The outer edge of the grid and unloaded tiles are drawn at height 0.
            float minHeight = 0.f;
            float maxHeight = 0.f;
            for (int r = row; r < row + stride; ++r)
            {
                for (int c = col; c < col + stride; ++c)
                {
                    const TerrainStreamer::HeightRange range = streamer.getVisibleHeightRange(r, c);
                    minHeight = std::min(minHeight, range.min);
                    maxHeight = std::max(maxHeight, range.max);
                }
            }

            const glm::vec2 originTexel(col * kQuadsPerSide, row * kQuadsPerSide);
            const glm::vec2 worldMin = glm::vec2(gridOrigin.x, gridOrigin.y) + originTexel * WCS::kTexelSizeM;
            const float worldSize = static_cast<float>(kQuadsPerSide * stride) * WCS::kTexelSizeM;

            if (frustum.mayContain({worldMin.x, minHeight, worldMin.y},
                                   {worldMin.x + worldSize, maxHeight, worldMin.y + worldSize}))
            {
                m_instances.push_back({originTexel, static_cast<float>(stride)});
            }
        }
    }

    glBindBuffer(GL_ARRAY_BUFFER, m_instanceBuffer);
    glBufferData(GL_ARRAY_BUFFER, m_instances.size() * sizeof(Instance), m_instances.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void TerrainPatches::draw() const
{
    if (m_instances.empty()) { return; }

    glBindVertexArray(m_vao);
    glDrawElementsInstanced(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_SHORT, nullptr,
                            static_cast<GLsizei>(m_instances.size()));
    glBindVertexArray(0);
}
