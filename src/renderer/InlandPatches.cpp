#include "renderer/InlandPatches.h"
#include "environment/TerrainStreamer.h"
#include "renderer/Frustum.h"

#include <algorithm>
#include <cstddef>

namespace WCS = WorldCoordinates::Square;

namespace {
constexpr int   CELLS = WCS::kTileResolution, STRIDE = CELLS + WCS::kApronTexels;
constexpr float TEXEL = WCS::kTexelSizeM;
}

InlandPatches::~InlandPatches()
{
    for (auto& [at, patch] : m_patches) release(patch);
}

void InlandPatches::release(Patch& patch)
{
    if (patch.vao == 0) return;
    const GLuint buffers[] = { patch.vertices, patch.indices };
    glDeleteVertexArrays(1, &patch.vao);
    glDeleteBuffers(2, buffers);
    patch = {};
}

InlandPatches::Mesh InlandPatches::build(const float* water, const float* land, const glm::vec2& corner, float seaLevel)
{
    constexpr float MOUTH = 0.05f; // Metres above the sea. Must match Land::inlandAt
    const auto known = [&](int i) { return water[i] > TerrainStreamer::kNoWater; };

    // How the water rises at a corner, from the neighbours that have any
    const auto riseAt = [&](int row, int col)
    {
        const auto along = [&](int step, int place)
        {
            const int here = row * STRIDE + col, back = place > 0 && known(here - step) ? 1 : 0, on = place < CELLS && known(here + step) ? 1 : 0;
            return back + on == 0 ? 0.0f : (water[here + on * step] - water[here - back * step]) / (static_cast<float>(back + on) * TEXEL);
        };
        return glm::vec2(along(1, col), along(STRIDE, row));
    };

    // Cells share their corners. Level ones could be joined, but then tiny gaps would show between them
    Mesh mesh;
    std::vector<GLuint> numbers(STRIDE * STRIDE, 0); // Of the corners, from 1
    const auto numberOf = [&](int row, int col)
    {
        GLuint& number = numbers[row * STRIDE + col];
        if (number == 0)
        {
            mesh.vertices.push_back({ { corner.x + col * TEXEL, water[row * STRIDE + col], corner.y + row * TEXEL }, riseAt(row, col) });
            number = static_cast<GLuint>(mesh.vertices.size());
        }
        return number - 1;
    };
    for (int row = 0; row < CELLS; ++row)
        for (int col = 0; col < CELLS; ++col)
        {
            const int corners[] = { row * STRIDE + col, row * STRIDE + col + 1, (row + 1) * STRIDE + col, (row + 1) * STRIDE + col + 1 };
            if (!std::ranges::all_of(corners, known)
                || std::ranges::none_of(corners, [&](int i) { return water[i] > land[i] && water[i] > seaLevel + MOUTH; })) continue;
            const GLuint nw = numberOf(row, col), ne = numberOf(row, col + 1), sw = numberOf(row + 1, col), se = numberOf(row + 1, col + 1);
            mesh.indices.insert(mesh.indices.end(), { nw, sw, ne, ne, sw, se });
        }
    return mesh;
}

void InlandPatches::select(const TerrainStreamer& terrain, const glm::mat4& viewProj, const glm::vec3& camera, float seaLevel)
{
    const Frustum frustum(viewProj);
    const auto    origin = terrain.getOriginTile();
    const auto    tiles  = terrain.getActiveSubgrid();

    std::erase_if(m_patches, [&](auto& entry)
    {
        const bool isGone = std::ranges::none_of(tiles, [&](const auto& tile)
        {
            return tile.valid && entry.first == std::pair(tile.coord.row, tile.coord.col);
        });
        if (isGone) release(entry.second);
        return isGone;
    });

    m_chosen.clear();
    for (const auto& tile : tiles)
    {
        if (!tile.valid) continue;
        const auto [it, isNew] = m_patches.try_emplace({ tile.coord.row, tile.coord.col });
        Patch& patch = it->second;
        if (const float* water = isNew ? terrain.getWaterData(tile.coord) : nullptr)
        {
            const glm::vec2 corner = glm::vec2(tile.coord.col - origin.col, tile.coord.row - origin.row) * (CELLS * TEXEL);
            const Mesh mesh = build(water, tile.heightData, corner, seaLevel);
            if (!mesh.indices.empty())
            {
                patch.count = static_cast<GLsizei>(mesh.indices.size());
                patch.low = patch.high = mesh.vertices.front().place;
                for (const Vertex& vertex : mesh.vertices)
                {
                    patch.low  = glm::min(patch.low, vertex.place);
                    patch.high = glm::max(patch.high, vertex.place);
                }
                glGenVertexArrays(1, &patch.vao);
                glGenBuffers(1, &patch.vertices);
                glGenBuffers(1, &patch.indices);
                glBindVertexArray(patch.vao);
                glBindBuffer(GL_ARRAY_BUFFER, patch.vertices);
                glBufferData(GL_ARRAY_BUFFER, mesh.vertices.size() * sizeof(Vertex), mesh.vertices.data(), GL_STATIC_DRAW);
                glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), nullptr);
                glEnableVertexAttribArray(0);
                glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), reinterpret_cast<const void*>(offsetof(Vertex, rise)));
                glEnableVertexAttribArray(1);
                glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, patch.indices);
                glBufferData(GL_ELEMENT_ARRAY_BUFFER, mesh.indices.size() * sizeof(GLuint), mesh.indices.data(), GL_STATIC_DRAW);
                glBindVertexArray(0);
                glBindBuffer(GL_ARRAY_BUFFER, 0);
            }
        }
        if (patch.count > 0 && frustum.mayContain(patch.low, patch.high)) m_chosen.push_back(&patch);
    }

    const auto distance = [&](const Patch* patch) { return glm::distance(camera, glm::clamp(camera, patch->low, patch->high)); };
    std::ranges::sort(m_chosen, {}, distance);
}

void InlandPatches::draw() const
{
    for (const Patch* patch : m_chosen)
    {
        glBindVertexArray(patch->vao);
        glDrawElements(GL_TRIANGLES, patch->count, GL_UNSIGNED_INT, nullptr);
    }
    glBindVertexArray(0);
}
