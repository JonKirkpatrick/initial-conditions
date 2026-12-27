#include "environment/PropColliders.h"
#include "renderer/Model.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {

/// How far a circle must move to stop touching a convex outline, or zero if it is clear.
glm::vec2 separation(const std::vector<glm::vec2>& outline, glm::vec2 centre, float radius)
{
    float     nearestDistance = std::numeric_limits<float>::max();
    glm::vec2 nearest(0.0f);
    float     innermost = -std::numeric_limits<float>::max();
    glm::vec2 exit(0.0f);

    for (std::size_t i = 0; i < outline.size(); ++i)
    {
        const glm::vec2 a = outline[i];
        const glm::vec2 edge = outline[(i + 1) % outline.size()] - a;
        const glm::vec2 outward = glm::normalize(glm::vec2(edge.y, -edge.x));

        const float side = glm::dot(centre - a, outward);
        if (side > innermost) { innermost = side; exit = outward; }

        const float along = glm::clamp(glm::dot(centre - a, edge) / glm::dot(edge, edge), 0.0f, 1.0f);
        const glm::vec2 offset = centre - (a + edge * along);
        const float distance = glm::length(offset);
        if (distance < nearestDistance) { nearestDistance = distance; nearest = offset; }
    }

    constexpr float ON_EDGE = 0.0001f; // Too close to the edge to take a direction from it
    if (innermost <= ON_EDGE)      return exit * (radius - innermost); // The centre is inside
    if (nearestDistance >= radius) return glm::vec2(0.0f);
    return nearest * ((radius - nearestDistance) / nearestDistance);
}

} // namespace

template <typename Visit>
void PropColliders::forEachCell(glm::vec2 min, glm::vec2 max, Visit&& visit)
{
    const glm::ivec2 first(glm::floor(min / CELL_SIZE)), last(glm::floor(max / CELL_SIZE));
    for (int x = first.x; x <= last.x; ++x)
    {
        for (int z = first.y; z <= last.y; ++z)
        {
            visit(std::uint64_t(std::uint32_t(x)) << 32 | std::uint32_t(z));
        }
    }
}

void PropColliders::add(const ModelCollider& shape, const ModelInstance& instance)
{
    const glm::vec3 origin(instance.positionAndScale);
    const float     scale = instance.positionAndScale.w;
    const glm::quat rotation(instance.rotation.w, instance.rotation.x, instance.rotation.y, instance.rotation.z);

    Shape world{ {}, origin.y + shape.bottom * scale, origin.y + shape.top * scale };
    glm::vec2 min(std::numeric_limits<float>::max()), max(-std::numeric_limits<float>::max());
    for (const glm::vec2& corner : shape.outline)
    {
        const glm::vec3 p = origin + rotation * glm::vec3(corner.x, 0.0f, corner.y) * scale;
        world.outline.emplace_back(p.x, p.z);
        min = glm::min(min, world.outline.back());
        max = glm::max(max, world.outline.back());
    }

    const auto index = static_cast<std::uint32_t>(m_shapes.size());
    m_shapes.push_back(std::move(world));
    forEachCell(min, max, [&](std::uint64_t cell) { m_cells[cell].push_back(index); });
}

void PropColliders::clear()
{
    m_shapes.clear();
    m_cells.clear();
}

bool PropColliders::pushOut(glm::vec2& position, const Body& body, glm::vec2& velocity) const
{
    // Leaving one shape can mean entering its neighbour, so repeat until nothing moves
    constexpr int   MAX_PASSES = 6;
    constexpr float TOUCHING   = 0.001f;

    for (int pass = 0; pass < MAX_PASSES; ++pass)
    {
        bool moved = false;
        forEachCell(position - body.radius, position + body.radius, [&](std::uint64_t cell)
        {
            const auto it = m_cells.find(cell);
            if (it == m_cells.end()) return;

            for (const std::uint32_t index : it->second)
            {
                const Shape& shape = m_shapes[index];
                if (body.feet >= shape.top || body.head <= shape.bottom) continue;

                const glm::vec2 push = separation(shape.outline, position, body.radius);
                const float distance = glm::length(push);
                if (distance <= TOUCHING) continue;

                position += push;
                moved = true;
                const glm::vec2 outward = push / distance;
                velocity -= outward * std::min(glm::dot(velocity, outward), 0.0f);
            }
        });
        if (!moved) return true;
    }
    return false;
}

sf::Vector2f PropColliders::slide(sf::Vector2f from, sf::Vector2f to, const Body& body, glm::vec3& velocity) const
{
    if (m_shapes.empty()) return to;

    glm::vec2 position(from.x, from.y);
    glm::vec2 flatVelocity(velocity.x, velocity.z);

    // A body that starts wedged between props may walk out freely, or it could never leave
    glm::vec2 start = position, ignored(0.0f);
    if (!pushOut(start, body, ignored)) return to;

    const glm::vec2 move = glm::vec2(to.x, to.y) - position;

    // Short steps, so that a slow frame cannot carry the body through a thin prop
    const int       steps = std::max(1, static_cast<int>(std::ceil(glm::length(move) / (body.radius * 0.5f))));
    const glm::vec2 step  = move / static_cast<float>(steps);

    for (int i = 0; i < steps; ++i)
    {
        glm::vec2 next = position + step;
        if (!pushOut(next, body, flatVelocity))
        {
            // Too tight a gap to stand in, so stop short of it
            flatVelocity = glm::vec2(0.0f);
            break;
        }
        position = next;
    }

    velocity.x = flatVelocity.x;
    velocity.z = flatVelocity.y;
    return { position.x, position.y };
}
