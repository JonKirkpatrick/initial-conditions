#include "environment/PlantGrowth.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace {

std::uint32_t mix(std::uint32_t h)
{
    h ^= h >> 16; h *= 0x7feb352du;
    h ^= h >> 15; h *= 0x846ca68bu;
    return h ^ (h >> 16);
}

std::uint32_t hashOf(std::uint32_t seed, int x, int z)
{
    return mix(mix(seed + static_cast<std::uint32_t>(x) * 0x9e3779b9u) + static_cast<std::uint32_t>(z) * 0x85ebca6bu);
}

/// Random numbers from 0 to 1 that belong to one spot on the land.
class Dice {
public:
    explicit Dice(std::uint32_t start) : m_state(start) {}
    float roll() { return static_cast<float>(mix(m_state += 0x9e3779b9u) >> 8) / 16777216.0f; }
private:
    std::uint32_t m_state;
};

/// 1 within a range, falling to 0 over a margin at either end, inside the range.
float within(const PlantRange& range, float value, float margin)
{
    margin = std::min(margin, 0.5f * (range.most - range.least));
    if (value < range.least || value > range.most) return 0.0f;
    if (margin <= 0.0f) return 1.0f;
    return std::min({ 1.0f, (value - range.least) / margin, (range.most - value) / margin });
}

} // namespace

PlantGrowth::PlantGrowth(std::vector<PlantKind> kinds, std::uint32_t seed, std::vector<std::size_t> patchesOf)
    : m_kinds(std::move(kinds))
    , m_patchesOf(std::move(patchesOf))
    , m_seed(mix(seed))
{
    for (std::size_t k = m_patchesOf.size(); k < m_kinds.size(); ++k) m_patchesOf.push_back(k);
}

float PlantGrowth::patches(glm::vec2 xz, float metres, std::uint32_t which) const
{
    const glm::vec2  p    = xz / metres;
    const glm::vec2  cell = glm::floor(p);
    const glm::ivec2 c(cell);
    glm::vec2        t    = p - cell;
    t = t * t * (3.0f - 2.0f * t);
    const auto corner = [&](int x, int z) { return static_cast<float>(hashOf(m_seed ^ mix(which), c.x + x, c.y + z) >> 8) / 16777216.0f; };
    return glm::mix(glm::mix(corner(0, 0), corner(1, 0), t.x), glm::mix(corner(0, 1), corner(1, 1), t.x), t.y);
}

float PlantGrowth::woodsAt(glm::vec2 xz) const
{
    // Turned against each other, so that the woods have no straight edges
    const glm::vec2 turned(0.8f * xz.x - 0.6f * xz.y, 0.6f * xz.x + 0.8f * xz.y);
    const float sum = 0.55f * patches(xz, 420.0f, 1) + 0.30f * patches(turned, 170.0f, 2) + 0.15f * patches(xz, 45.0f, 3);
    return glm::smoothstep(0.22f, 0.78f, sum);
}

std::vector<WildPlant> PlantGrowth::grow(PlantSize size, glm::ivec2 cell, const PlantGround& ground,
                                         const std::vector<KeepClear>& keepClear) const
{
    // One plant at most grows at each spot. Spots lie anywhere in their square, so that no rows show from afar
    const float cellSide = cellSize(size);
    const int   spots    = size == PlantSize::Tree ? 20 : 16; // Along the side of a cell
    const float spacing  = cellSide / spots;
    const float hectare  = 10000.0f / (spacing * spacing);    // Spots in one
    const float apart    = size == PlantSize::Tree ? 2.4f : 0.0f; // Metres between two trunks

    const auto startOf = [&](int x, int z) { return hashOf(m_seed + static_cast<std::uint32_t>(size), x, z); };
    const auto spotAt  = [&](int x, int z, Dice& dice)
    {
        const float aside = dice.roll(), along = dice.roll();
        return spacing * glm::vec2(x + aside, z + along);
    };

    const glm::vec2 corner = glm::vec2(cell) * cellSide;
    const glm::vec2 middle = corner + 0.5f * cellSide;
    std::vector<KeepClear> near;
    for (const KeepClear& c : keepClear)
    {
        const float radius = size == PlantSize::Tree ? c.ofTrees : c.ofPlants;
        const glm::vec2 beyond = glm::abs(c.centre - middle) - 0.5f * cellSide;
        if (radius > 0.0f && std::max(beyond.x, beyond.y) < radius) near.push_back(c);
    }

    std::vector<WildPlant> plants;
    std::vector<float>     chances(m_kinds.size());
    for (int row = 0; row < spots; ++row)
    {
        for (int col = 0; col < spots; ++col)
        {
            const int spotX = cell.x * spots + col, spotZ = cell.y * spots + row;
            const std::uint32_t start = startOf(spotX, spotZ);
            Dice dice(start);
            const glm::vec2 xz = spotAt(spotX, spotZ, dice);

            const float height = ground.height(xz.x, xz.y);
            const float above  = height - ground.seaLevel;
            if (above <= 0.0f) continue;

            constexpr float STEP = 3.0f;
            const glm::vec2 slope((ground.height(xz.x + STEP, xz.y) - ground.height(xz.x - STEP, xz.y)) / (2.0f * STEP),
                                  (ground.height(xz.x, xz.y + STEP) - ground.height(xz.x, xz.y - STEP)) / (2.0f * STEP));
            const float steep = glm::degrees(std::atan(glm::length(slope)));
            const float woods = woodsAt(xz);

            // The lowest land around, and how much higher it is on average
            const auto around = [&](float metres)
            {
                float lowest = height, sum = 0.0f;
                for (int i = 0; i < 8; ++i)
                {
                    const float angle = glm::quarter_pi<float>() * i;
                    const float h = ground.height(xz.x + metres * std::cos(angle), xz.y + metres * std::sin(angle));
                    lowest = std::min(lowest, h);
                    sum += h;
                }
                return std::pair(lowest, sum / 8.0f - height);
            };

            // Metres to the nearest spot that goes before this one, among those close enough to matter. Of two
            // spots that are too close, the same one always gives way, whichever cell is planted first
            float nextAhead = -1.0f;
            const auto toNextAhead = [&]
            {
                if (nextAhead >= 0.0f) return nextAhead;
                nextAhead = 2.0f * spacing;
                for (int z = spotZ - 2; z <= spotZ + 2; ++z)
                {
                    for (int x = spotX - 2; x <= spotX + 2; ++x)
                    {
                        const std::uint32_t other = startOf(x, z);
                        if (other < start || (x == spotX && z == spotZ)) continue;
                        Dice others(other);
                        nextAhead = std::min(nextAhead, glm::distance(spotAt(x, z, others), xz));
                    }
                }
                return nextAhead;
            };

            float total = 0.0f;
            for (std::size_t k = 0; k < m_kinds.size(); ++k)
            {
                chances[k] = 0.0f;
                if (!m_kinds[k].growth || m_kinds[k].growth->size != size) continue;
                const PlantGrowthRules& rules = *m_kinds[k].growth;

                float chance = rules.perHectare / hectare
                             * within(rules.height, above, 0.15f * (rules.height.most - rules.height.least))
                             * within(rules.slope, steep, rules.slope.least > 0.0f ? 3.0f : 0.0f)
                             * (steep > 0.8f * rules.slope.most ? 0.5f : 1.0f)
                             * within({ rules.woods.least > 0.0f ? rules.woods.least : -1.0f, rules.woods.most < 1.0f ? rules.woods.most : 2.0f }, woods, 0.12f);
                if (chance > 0.0f && rules.patches > 0.0f) // Twice as many in some places and none in others
                    chance *= 2.0f * glm::smoothstep(0.30f, 0.70f, patches(xz, rules.patches, 100 + static_cast<std::uint32_t>(m_patchesOf[k])));
                if (chance > 0.0f && rules.nearWater > 0.0f && around(std::min(rules.nearWater, LOOKS_AROUND)).first >= ground.seaLevel) chance = 0.0f;
                if (chance > 0.0f && rules.inHollows && around(24.0f).second < 0.25f) chance = 0.0f;
                if (chance > 0.0f && rules.room > 0.0f)
                {
                    // Few spots have that much room, so those that do have to make up for the rest
                    if (toNextAhead() < rules.room) chance = 0.0f;
                    else chance *= std::max(1.0f, glm::pi<float>() * rules.room * rules.room / (spacing * spacing));
                }
                chances[k] = chance;
                total += chance;
            }
            float pick = dice.roll() * std::max(total, 1.0f);
            if (total <= 0.0f || pick >= total) continue;

            std::size_t kind = 0;
            for (std::size_t k = 0; k < m_kinds.size(); ++k)
            {
                if (chances[k] <= 0.0f) continue;
                kind = k;
                if (pick < chances[k]) break;
                pick -= chances[k];
            }

            if (std::ranges::any_of(near, [&](const KeepClear& c)
                { return glm::distance(c.centre, xz) < (size == PlantSize::Tree ? c.ofTrees : c.ofPlants); })) continue;

            if (apart > 0.0f && toNextAhead() < apart) continue;

            const PlantRange& scale = m_kinds[kind].growth->scale;
            // More are small than large
            const float yaw = dice.roll() * glm::two_pi<float>(), big = dice.roll(), variety = dice.roll();
            plants.push_back({ kind, { xz.x, height, xz.y }, yaw, glm::mix(scale.least, scale.most, std::pow(big, 1.4f)), variety });
        }
    }
    return plants;
}
