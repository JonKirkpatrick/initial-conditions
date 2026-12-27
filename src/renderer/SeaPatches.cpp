#include "renderer/SeaPatches.h"
#include "renderer/Frustum.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr int   QUADS         = 16;      // Along one side of a patch
constexpr int   LEVELS        = 8;       // Each has quads twice the size of the one before
constexpr float FINEST_QUAD   = 0.5f;    // Metres
constexpr float REACH         = 5000.0f; // Metres from the camera
constexpr float HIGHEST_WAVE  = 4.0f;    // Metres, up, down or sideways

// Distances, in quads, where blending into the next level starts and ends. Must match ocean.vert
constexpr float MORPH_START = 61.0f;
constexpr float MORPH_END   = 76.0f;

// A finer patch reaches at most one diagonal of its parent past MORPH_END. The parent's level must
// not blend before that, or their edges would not meet
static_assert(MORPH_START * 2.0f >= MORPH_END + QUADS * 2.0f * 1.41422f, "Sea detail levels are too close together");

constexpr float quadSize(int level) { return FINEST_QUAD * static_cast<float>(1 << level); }

} // namespace

struct SeaPatches::Selection
{
    Frustum   frustum;
    glm::vec2 cameraXZ;
    float     seaLevel;
};

SeaPatches::SeaPatches()
{
    std::vector<glm::vec2> vertices;
    for (int row = 0; row <= QUADS; ++row)
        for (int col = 0; col <= QUADS; ++col)
            vertices.emplace_back(col, row);

    std::vector<GLushort> indices;
    for (int row = 0; row < QUADS; ++row)
        for (int col = 0; col < QUADS; ++col)
        {
            const auto topLeft     = static_cast<GLushort>(row * (QUADS + 1) + col);
            const auto topRight    = static_cast<GLushort>(topLeft + 1);
            const auto bottomLeft  = static_cast<GLushort>(topLeft + QUADS + 1);
            const auto bottomRight = static_cast<GLushort>(bottomLeft + 1);
            indices.insert(indices.end(), { topLeft, bottomLeft, topRight, topRight, bottomLeft, bottomRight });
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

SeaPatches::~SeaPatches()
{
    const GLuint buffers[] = { m_vertexBuffer, m_indexBuffer, m_instanceBuffer };
    glDeleteVertexArrays(1, &m_vao);
    glDeleteBuffers(3, buffers);
}

void SeaPatches::select(const glm::mat4& viewProj, const glm::vec3& cameraPos, float seaLevel)
{
    const Selection selection{ Frustum(viewProj), { cameraPos.x, cameraPos.z }, seaLevel };

    // Patches lie at whole multiples of their size, so that vertices never slide along the water
    const float     size  = quadSize(LEVELS - 1) * QUADS;
    const glm::vec2 first = glm::floor((selection.cameraXZ - REACH) / size);
    const glm::vec2 last  = glm::floor((selection.cameraXZ + REACH) / size);

    m_instances.clear();
    for (float z = first.y; z <= last.y; ++z)
        for (float x = first.x; x <= last.x; ++x)
            addPatch(selection, LEVELS - 1, glm::vec2(x, z) * size);

    // Near waves hide the ones behind them, so drawing them first saves work
    const auto distance = [&](const Instance& patch) {
        return glm::distance(patch.origin + patch.quadSize * QUADS * 0.5f, selection.cameraXZ);
    };
    std::sort(m_instances.begin(), m_instances.end(),
              [&](const Instance& a, const Instance& b) { return distance(a) < distance(b); });

    glBindBuffer(GL_ARRAY_BUFFER, m_instanceBuffer);
    glBufferData(GL_ARRAY_BUFFER, m_instances.size() * sizeof(Instance), m_instances.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void SeaPatches::addPatch(const Selection& selection, int level, const glm::vec2& origin)
{
    const float     size = quadSize(level) * QUADS;
    const glm::vec3 low(origin.x, selection.seaLevel, origin.y);
    const glm::vec3 high(origin.x + size, selection.seaLevel, origin.y + size);
    if (!selection.frustum.mayContain(low - HIGHEST_WAVE, high + HIGHEST_WAVE)) return;

    const glm::vec2 nearest = glm::clamp(selection.cameraXZ, origin, origin + size);
    if (level > 0 && glm::distance(selection.cameraXZ, nearest) < MORPH_END * quadSize(level - 1))
    {
        for (int child = 0; child < 4; ++child)
            addPatch(selection, level - 1, origin + glm::vec2(child % 2, child / 2) * size * 0.5f);
        return;
    }
    m_instances.push_back({ origin, quadSize(level) });
}

void SeaPatches::draw() const
{
    if (m_instances.empty()) return;

    glBindVertexArray(m_vao);
    glDrawElementsInstanced(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_SHORT, nullptr,
                            static_cast<GLsizei>(m_instances.size()));
    glBindVertexArray(0);
}
