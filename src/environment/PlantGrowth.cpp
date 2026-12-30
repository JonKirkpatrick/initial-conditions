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

CoverKind PlantGrowth::coverAt(glm::vec2 xz, const PlantGround& ground) const
{
    if (!ground.cover) return {};
    constexpr float WAVER = 14.0f, ACROSS = 38.0f; // Metres
    const glm::vec2 at = xz + WAVER * (2.0f * glm::vec2(patches(xz, ACROSS, 4), patches(xz, ACROSS, 5)) - 1.0f);
    return ground.cover(at.x, at.y);
}

namespace {

constexpr float LARGEST_ROCK = 9.0f; ///< Metres from the middle of a rock within which nothing else looks for it.

/// One plant at most grows at each spot.
struct Spots {
    int   perCell; ///< Along its side.
    float spacing; ///< Metres.
    float apart;   ///< Metres between two of them, or 0 if it does not matter.
};

Spots spotsOf(PlantSize size)
{
    const int count = size == PlantSize::Tree ? 20 : size == PlantSize::Rock ? 8 : 16;
    return { count, PlantGrowth::cellSize(size) / count, size == PlantSize::Tree ? 2.4f : size == PlantSize::Rock ? 7.0f : 0.0f };
}

/// Metres that stay free beside a road.
float roadside(PlantSize size)
{
    return size == PlantSize::Tree ? 2.5f : size == PlantSize::Rock ? 5.0f : 0.3f;
}

} // namespace

std::vector<WildPlant> PlantGrowth::grow(PlantSize size, glm::ivec2 cell, const PlantGround& ground,
                                         const std::vector<KeepClear>& keepClear) const
{
    const int        count = spotsOf(size).perCell;
    const glm::ivec2 first = cell * count, last = first + count - 1;
    const float      side  = cellSize(size);
    const glm::vec2  low   = glm::vec2(cell) * side, high = low + side;

    std::vector<KeepClear> near;
    for (const KeepClear& c : keepClear)
    {
        // Also those that only keep away a rock beyond the edge, or this cell would know of rocks that are not there
        const float radius = std::max(c.ofTrees, c.ofPlants) + 2.0f * LARGEST_ROCK;
        if (glm::distance(c.centre, glm::clamp(c.centre, low, high)) < radius) near.push_back(c);
    }
    if (size == PlantSize::Rock) return growAt(size, first, last, ground, near);

    // The rocks were there first
    const float spacing = spotsOf(PlantSize::Rock).spacing;
    const auto  rocks   = growAt(PlantSize::Rock, glm::ivec2(glm::floor((low - LARGEST_ROCK) / spacing)),
                                 glm::ivec2(glm::floor((high + LARGEST_ROCK) / spacing)), ground, near);
    for (const WildPlant& rock : rocks)
    {
        constexpr float TRUNK = 1.0f, CLOSE = 0.8f; // Metres of room for a trunk, share of the radius that small plants keep out of
        const float radius = m_kinds[rock.kind].radius * rock.scale;
        near.push_back({ { rock.position.x, rock.position.z }, radius + TRUNK, radius * CLOSE });
    }
    return growAt(size, first, last, ground, near);
}

std::vector<WildPlant> PlantGrowth::growAt(PlantSize size, glm::ivec2 from, glm::ivec2 to, const PlantGround& ground,
                                           const std::vector<KeepClear>& keepClear) const
{
    // Spots lie anywhere in their square, so that no rows show from afar
    const auto [perCell, spacing, apart] = spotsOf(size);
    const float hectare = 10000.0f / (spacing * spacing); // Spots in one

    const auto startOf = [&](int x, int z) { return hashOf(m_seed + static_cast<std::uint32_t>(size), x, z); };
    const auto spotAt  = [spacing](int x, int z, Dice& dice)
    {
        const float aside = dice.roll(), along = dice.roll();
        return spacing * glm::vec2(x + aside, z + along);
    };

    std::vector<WildPlant> plants;
    std::vector<float>     chances(m_kinds.size());
    if (std::ranges::none_of(m_kinds, [&](const PlantKind& kind) { return kind.growth && kind.growth->size == size; })) return plants;
    for (int spotZ = from.y; spotZ <= to.y; ++spotZ)
    {
        for (int spotX = from.x; spotX <= to.x; ++spotX)
        {
            const std::uint32_t start = startOf(spotX, spotZ);
            Dice dice(start);
            const glm::vec2 xz = spotAt(spotX, spotZ, dice);

            const float height = ground.height(xz.x, xz.y);
            const float above  = height - ground.seaLevel;
            if (above <= 0.0f || height <= ground.waterAt(xz.x, xz.y)) continue;
            if (ground.toRoad && ground.toRoad(xz.x, xz.y) < roadside(size)) continue;

            constexpr float STEP = 3.0f;
            const glm::vec2 slope((ground.height(xz.x + STEP, xz.y) - ground.height(xz.x - STEP, xz.y)) / (2.0f * STEP),
                                  (ground.height(xz.x, xz.y + STEP) - ground.height(xz.x, xz.y - STEP)) / (2.0f * STEP));
            const float steep = glm::degrees(std::atan(glm::length(slope)));
            const CoverKind cover = coverAt(xz, ground);
            const float woods = glm::mix(cover.woods.least, cover.woods.most, woodsAt(xz));
            const float share = size == PlantSize::Tree ? cover.trees : size == PlantSize::Rock ? cover.rocks : cover.plants;
            if (share <= 0.0f) continue;

            // Whether there is water around, and how much higher the land there is on average
            const auto around = [&](float metres)
            {
                bool  isWet = false;
                float sum   = 0.0f;
                for (int i = 0; i < 8; ++i)
                {
                    const float angle = glm::quarter_pi<float>() * i;
                    const glm::vec2 there = xz + metres * glm::vec2(std::cos(angle), std::sin(angle));
                    const float h = ground.height(there.x, there.y);
                    isWet = isWet || h < ground.waterAt(there.x, there.y);
                    sum += h;
                }
                return std::pair(isWet, sum / 8.0f - height);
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

                float chance = share * rules.perHectare / hectare
                             * within(rules.height, above, 0.15f * (rules.height.most - rules.height.least))
                             * within(rules.slope, steep, rules.slope.least > 0.0f ? 3.0f : 0.0f)
                             * (steep > 0.8f * rules.slope.most ? 0.5f : 1.0f)
                             * within({ rules.woods.least > 0.0f ? rules.woods.least : -1.0f, rules.woods.most < 1.0f ? rules.woods.most : 2.0f }, woods, 0.12f);
                if (chance > 0.0f && rules.patches > 0.0f) // Twice as many in some places and none in others
                    chance *= 2.0f * glm::smoothstep(0.30f, 0.70f, patches(xz, rules.patches, 100 + static_cast<std::uint32_t>(m_patchesOf[k])));
                if (chance > 0.0f && rules.nearWater > 0.0f && !around(std::min(rules.nearWater, LOOKS_AROUND)).first) chance = 0.0f;
                if (chance > 0.0f && rules.inHollows && !cover.isWet && around(24.0f).second < 0.25f) chance = 0.0f;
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

            if (apart > 0.0f && toNextAhead() < apart) continue;

            const PlantRange& scale = m_kinds[kind].growth->scale;
            const float yaw = dice.roll() * glm::two_pi<float>(), big = dice.roll(), variety = dice.roll();
            const float grown = glm::mix(scale.least, scale.most, std::pow(big, 1.4f)); // More are small than large
            const float reach = size == PlantSize::Rock ? m_kinds[kind].radius * grown : 0.0f;
            if (std::ranges::any_of(keepClear, [&](const KeepClear& c)
            {
                const float free = size == PlantSize::Plant ? c.ofPlants : c.ofTrees;
                return free > 0.0f && glm::distance(c.centre, xz) < free + reach;
            })) continue;
            plants.push_back({ kind, { xz.x, height, xz.y }, yaw, grown, variety });
        }
    }
    return plants;
}
