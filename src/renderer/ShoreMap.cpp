#include "renderer/ShoreMap.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <chrono>
#include <cmath>

ShoreMap::ShoreMap()
{
    glGenTextures(1, &m_texture);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, SIZE, SIZE, 0, GL_RGBA, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
}

ShoreMap::~ShoreMap()
{
    glDeleteTextures(1, &m_texture);
}

void ShoreMap::follow(const glm::vec2& cameraXZ, const HeightQuery& height, float seaLevel, const glm::vec2& swell, int landVersion)
{
    const bool isFirst = m_map.cells.empty();
    if (m_next.valid())
    {
        if (m_next.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        show(m_next.get());
    }

    constexpr float TOO_FAR = 128.0f; // Metres
    if (!isFirst && landVersion == m_askedVersion && glm::distance(cameraXZ, m_askedCentre) < TOO_FAR) return;
    m_askedCentre  = cameraXZ;
    m_askedVersion = landVersion;

    // Always on the same grid, so that a new map agrees with the old one
    const glm::vec2    corner = (glm::round(cameraXZ / CELL) - SIZE * 0.5f) * CELL;
    std::vector<float> depths(SIZE * SIZE);
    #pragma omp parallel for schedule(static)
    for (int y = 0; y < SIZE; ++y)
        for (int x = 0; x < SIZE; ++x)
            depths[y * SIZE + x] = seaLevel - height(corner.x + x * CELL, corner.y + y * CELL);

    m_next = std::async(std::launch::async, measure, corner, std::move(depths), swell);
    if (isFirst) show(m_next.get());
}

ShoreMap::Map ShoreMap::measure(const glm::vec2& corner, std::vector<float> depths, const glm::vec2& swell)
{
    const auto at     = [](int x, int y) { return y * SIZE + x; };
    const auto inside = [](int i) { return std::clamp(i, 0, SIZE - 1); };

    // 1. Cells next to the waterline: how far it lies from them, going by the slope of the land
    std::vector<float> away(SIZE * SIZE, FURTHEST);
    std::vector<char>  isKnown(SIZE * SIZE, 0);
    for (int y = 0; y < SIZE; ++y)
        for (int x = 0; x < SIZE; ++x)
        {
            const float here = depths[at(x, y)];
            float nearest = FURTHEST;
            glm::vec2 across(FURTHEST);
            const glm::ivec2 sides[] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            for (const glm::ivec2& side : sides)
            {
                const float there = depths[at(inside(x + side.x), inside(y + side.y))];
                if ((here > 0.0f) == (there > 0.0f)) continue;
                float& along = side.x != 0 ? across.x : across.y;
                along = std::min(along, CELL * here / (here - there));
            }
            if (across.x < FURTHEST && across.y < FURTHEST)
                nearest = across.x * across.y / std::max(glm::length(across), 0.001f); // To the line through both
            else
                nearest = std::min(across.x, across.y);
            if (nearest >= FURTHEST) continue;
            away[at(x, y)]    = nearest;
            isKnown[at(x, y)] = 1;
        }

    // 2. Spread that over the rest, sweeping across from each corner in turn
    for (int sweep = 0; sweep < 8; ++sweep)
    {
        const bool leftwards = sweep & 1, upwards = sweep & 2;
        for (int j = 0; j < SIZE; ++j)
            for (int i = 0; i < SIZE; ++i)
            {
                const int x = leftwards ? SIZE - 1 - i : i, y = upwards ? SIZE - 1 - j : j;
                if (isKnown[at(x, y)]) continue;
                const float a = std::min(away[at(inside(x - 1), y)], away[at(inside(x + 1), y)]);
                const float b = std::min(away[at(x, inside(y - 1))], away[at(x, inside(y + 1))]);
                const float found = std::abs(a - b) >= CELL ? std::min(a, b) + CELL
                                  : 0.5f * (a + b + std::sqrt(2.0f * CELL * CELL - (a - b) * (a - b)));
                away[at(x, y)] = std::min(away[at(x, y)], found);
            }
    }
    for (int i = 0; i < SIZE * SIZE; ++i)
        if (depths[i] <= 0.0f) away[i] = -away[i];

    // 3. Smooth it, as waves bend round corners instead of folding
    constexpr int   REACH = 7;    // Cells
    constexpr float WIDTH = 2.8f;
    std::vector<float> blurred(SIZE * SIZE);
    for (const bool sideways : { true, false })
    {
        for (int y = 0; y < SIZE; ++y)
            for (int x = 0; x < SIZE; ++x)
            {
                float sum = 0.0f, total = 0.0f;
                for (int k = -REACH; k <= REACH; ++k)
                {
                    const float share = std::exp(-0.5f * k * k / (WIDTH * WIDTH));
                    sum   += share * (sideways ? away[at(inside(x + k), y)] : away[at(x, inside(y + k))]);
                    total += share;
                }
                blurred[at(x, y)] = sum / total;
            }
        std::swap(away, blurred);
    }

    // 4. Directions, and how open each shore lies to the swell
    Map map{ corner, std::vector<glm::vec4>(SIZE * SIZE) };
    for (int y = 0; y < SIZE; ++y)
        for (int x = 0; x < SIZE; ++x)
        {
            const glm::vec2 rise(away[at(inside(x + 1), y)] - away[at(inside(x - 1), y)],
                                 away[at(x, inside(y + 1))] - away[at(x, inside(y - 1))]);
            const glm::vec2 gradient = rise / (2.0f * CELL);
            const float     length   = glm::length(gradient);
            const float     facing   = length > 0.01f ? -glm::dot(gradient / length, swell) : 0.0f;

            // Gone before the edge of the map, which would otherwise show
            const float toEdge   = static_cast<float>(std::min({ x, y, SIZE - 1 - x, SIZE - 1 - y })) * CELL;
            const float exposure = glm::mix(0.4f, 1.0f, glm::smoothstep(-0.6f, 0.5f, facing)) * glm::smoothstep(20.0f, 180.0f, toEdge);
            map.cells[at(x, y)] = { gradient, away[at(x, y)], exposure };
        }
    return map;
}

void ShoreMap::show(Map map)
{
    m_map = std::move(map);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, SIZE, SIZE, GL_RGBA, GL_FLOAT, m_map.cells.data());
    glBindTexture(GL_TEXTURE_2D, 0);
}

ShoreMap::Shore ShoreMap::at(const glm::vec2& xz) const
{
    if (m_map.cells.empty()) return { glm::vec2(0.0f), FURTHEST, 0.0f };

    const glm::vec2  place = glm::clamp((xz - m_map.corner) / CELL, 0.0f, SIZE - 1.001f);
    const glm::ivec2 cell(place);
    const glm::vec2  part  = place - glm::vec2(cell);
    const glm::vec4* first = &m_map.cells[cell.y * SIZE + cell.x];
    const glm::vec4  value = glm::mix(glm::mix(first[0], first[1], part.x), glm::mix(first[SIZE], first[SIZE + 1], part.x), part.y);
    return { { value.x, value.y }, value.z, value.w };
}

void ShoreMap::bind(int unit) const
{
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glUniform1i(Uniforms::Ocean::ShoreMap, unit);

    // To texture coordinates: start, and share of the map per metre
    glUniform3f(Uniforms::Ocean::ShoreArea, m_map.corner.x - 0.5f * CELL, m_map.corner.y - 0.5f * CELL, 1.0f / (SIZE * CELL));
}
