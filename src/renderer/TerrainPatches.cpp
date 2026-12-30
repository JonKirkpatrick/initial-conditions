#include "renderer/TerrainPatches.h"

#include "core/WorldCoordinates.hpp"
#include "environment/TerrainStreamer.h"
#include "renderer/Frustum.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>

namespace WCS = WorldCoordinates::Square;

static_assert(TerrainPatches::kQuadsPerSide * TerrainStreamer::kHeightRangesPerTile == WCS::kTileResolution,
              "A full-detail patch must cover exactly one height range");

namespace
{
/// Detail levels, finest first. Level n has 2^n height map texels per quad.
struct DetailLevel
{
    float morphStart; ///< Distance in meters where blending into the next level starts.
    float morphEnd;   ///< Distance in meters where it is complete and the next level takes over.
};

constexpr std::array<DetailLevel, 3> kLevels = {{
    {  700.f, 1000.f }, // 4 m quads, 256 m patches
    { 1750.f, 2200.f }, // 8 m quads, 512 m patches
    { 1.0e9f, 2.0e9f }, // 16 m quads, 1024 m patches, up to the edge of the grid
}};

constexpr float patchWorldSize(int level)
{
    return static_cast<float>(TerrainPatches::kQuadsPerSide << level) * WCS::kTexelSizeM;
}

/// A finer patch exists only where its parent comes closer than morphEnd, so it reaches at
/// most one parent diagonal further. The coarser level must not start blending before that,
/// or the edges between the two would not meet.
constexpr bool levelsMeetWithoutGaps()
{
    for (std::size_t i = 0; i + 1 < kLevels.size(); ++i)
    {
        const float parentDiagonal = patchWorldSize(static_cast<int>(i) + 1) * 1.41422f;
        if (kLevels[i].morphEnd <= kLevels[i].morphStart) { return false; }
        if (kLevels[i + 1].morphStart < kLevels[i].morphEnd + parentDiagonal) { return false; }
    }
    return true;
}
static_assert(levelsMeetWithoutGaps(), "Terrain detail levels are too close together");
static_assert((1 << (kLevels.size() - 1)) == TerrainStreamer::kHeightRangesPerTile,
              "The coarsest patch must cover exactly one tile, so that it stays put when the grid moves");
}

struct TerrainPatches::Selection
{
    const TerrainStreamer& streamer;
    Frustum   frustum;
    glm::vec2 gridOrigin;
    glm::vec2 cameraXZ;
    int       finestLevel;
};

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
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Instance),
                          reinterpret_cast<const void*>(offsetof(Instance, morphRange)));
    glEnableVertexAttribArray(2);
    glVertexAttribDivisor(2, 1);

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

void TerrainPatches::select(const TerrainStreamer& streamer, const glm::mat4& viewProj,
                            const glm::vec3& cameraPos, int finestLevel)
{
    const sf::Vector2f gridOrigin = streamer.getVisibleGridWorldOrigin();
    const Selection selection{ streamer, Frustum(viewProj), {gridOrigin.x, gridOrigin.y},
                               {cameraPos.x, cameraPos.z}, finestLevel };

    m_instances.clear();
    for (int row = 0; row < WCS::kVisibleGridDim; ++row)
    {
        for (int col = 0; col < WCS::kVisibleGridDim; ++col)
        {
            addPatch(selection, static_cast<int>(kLevels.size()) - 1, row, col);
        }
    }

    glBindBuffer(GL_ARRAY_BUFFER, m_instanceBuffer);
    glBufferData(GL_ARRAY_BUFFER, m_instances.size() * sizeof(Instance), m_instances.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void TerrainPatches::addPatch(const Selection& selection, int level, int row, int col)
{
    const int stride = 1 << level;
    const glm::vec2 originTexel(col * kQuadsPerSide * stride, row * kQuadsPerSide * stride);
    const glm::vec2 worldMin = selection.gridOrigin + originTexel * WCS::kTexelSizeM;
    const glm::vec2 worldMax = worldMin + patchWorldSize(level);

    // The last vertices of the grid are drawn as if there were no data.
    constexpr int kSections = WCS::kVisibleGridDim * TerrainStreamer::kHeightRangesPerTile;
    const bool isAtEdge = (row + 1) * stride >= kSections || (col + 1) * stride >= kSections;
    float minHeight = isAtEdge ? WCS::kNoDataHeight : std::numeric_limits<float>::max();
    float maxHeight = std::numeric_limits<float>::lowest();
    for (int r = row * stride; r < (row + 1) * stride; ++r)
    {
        for (int c = col * stride; c < (col + 1) * stride; ++c)
        {
            const TerrainStreamer::HeightRange range = selection.streamer.getVisibleHeightRange(r, c);
            minHeight = std::min(minHeight, range.min);
            maxHeight = std::max(maxHeight, range.max);
        }
    }

    if (!selection.frustum.mayContain({worldMin.x, minHeight, worldMin.y},
                                      {worldMax.x, maxHeight, worldMax.y}))
    {
        return;
    }

    const glm::vec2 nearest = glm::clamp(selection.cameraXZ, worldMin, worldMax);
    if (level > selection.finestLevel
        && glm::distance(selection.cameraXZ, nearest) < kLevels[level - 1].morphEnd)
    {
        for (int child = 0; child < 4; ++child)
        {
            addPatch(selection, level - 1, row * 2 + child / 2, col * 2 + child % 2);
        }
        return;
    }

    m_instances.push_back({originTexel, static_cast<float>(stride),
                           {kLevels[level].morphStart, kLevels[level].morphEnd}});
}

void TerrainPatches::draw() const
{
    if (m_instances.empty()) { return; }

    glBindVertexArray(m_vao);
    glDrawElementsInstanced(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_SHORT, nullptr,
                            static_cast<GLsizei>(m_instances.size()));
    glBindVertexArray(0);
}
