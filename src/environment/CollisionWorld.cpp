#include "environment/CollisionWorld.h"
#include "renderer/Model.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <limits>

CollisionWorld::Nearest CollisionWorld::nearestTo(const std::vector<glm::vec2>& outline, glm::vec2 point)
{
    constexpr float ON_EDGE = 0.0001f; // Too close to the edge to take a direction from it

    if (outline.size() == 1)
    {
        const glm::vec2 offset = point - outline[0];
        const float distance = glm::length(offset);
        if (distance <= ON_EDGE) return { glm::vec2(1.0f, 0.0f), 0.0f };
        return { offset / distance, distance };
    }

    float     nearestDistance = std::numeric_limits<float>::max();
    glm::vec2 nearest(0.0f);
    float     innermost = -std::numeric_limits<float>::max();
    glm::vec2 exit(0.0f);

    for (std::size_t i = 0; i < outline.size(); ++i)
    {
        const glm::vec2 a = outline[i];
        const glm::vec2 edge = outline[(i + 1) % outline.size()] - a;
        const glm::vec2 outward = glm::normalize(glm::vec2(edge.y, -edge.x));

        const float side = glm::dot(point - a, outward);
        if (side > innermost) { innermost = side; exit = outward; }

        const float along = glm::clamp(glm::dot(point - a, edge) / glm::dot(edge, edge), 0.0f, 1.0f);
        const glm::vec2 offset = point - (a + edge * along);
        const float distance = glm::length(offset);
        if (distance < nearestDistance) { nearestDistance = distance; nearest = offset; }
    }

    if (innermost <= ON_EDGE) return { exit, innermost }; // Inside
    return { nearest / nearestDistance, nearestDistance };
}

glm::vec2 CollisionWorld::separation(const Shape& shape, glm::vec2 centre, float radius)
{
    const Nearest nearest = nearestTo(shape.outline, centre);
    return nearest.outward * std::max(radius + shape.margin - nearest.distance, 0.0f);
}

CollisionWorld::Touch CollisionWorld::touchOf(const Shape& shape, const glm::vec3& centre, float radius)
{
    const glm::vec2 flat(centre.x, centre.z);
    const float height = centre.y - shape.riseAt(flat);
    if (height - radius >= shape.top || height + radius <= shape.bottom) return { glm::vec3(0.0f), -1.0f };

    const Nearest side  = nearestTo(shape.outline, flat);
    const float   above = height - shape.top, below = shape.bottom - height;
    const float   end   = std::max(above, below); // Negative between the bottom and top
    const glm::vec3 sideways(side.outward.x, 0.0f, side.outward.y);
    const glm::vec3 endways(0.0f, above > below ? 1.0f : -1.0f, 0.0f);

    if (side.distance > 0.0f && end > 0.0f) // Past the rim
    {
        const glm::vec3 offset = sideways * side.distance + endways * end;
        const float distance = glm::length(offset);
        return { offset / distance, radius - distance };
    }
    if (side.distance > end) return { sideways, radius - side.distance };
    return { endways, radius - end };
}

void CollisionWorld::forEachPropContact(const glm::vec3& centre, float radius,
                                        const std::function<void(const glm::vec3&, float, float)>& touch) const
{
    if (m_props.empty()) return;

    const glm::vec2 flat(centre.x, centre.z);
    std::vector<std::uint32_t> seen; // Large props are listed in several cells
    forEachCell(flat - radius, flat + radius, [&](std::uint64_t cell)
    {
        const auto it = m_cells.find(cell);
        if (it == m_cells.end()) return;

        for (const std::uint32_t index : it->second)
        {
            if (std::find(seen.begin(), seen.end(), index) != seen.end()) continue;
            seen.push_back(index);

            const Shape& shape = m_props[index];
            const auto [normal, depth] = touchOf(shape, centre, radius);
            if (depth <= 0.0f) continue;

            // Turning moves the surface at right angles to the way from the anchor
            const glm::vec3 surface = centre - normal * (radius - depth);
            const glm::vec2 arm     = glm::vec2(surface.x, surface.z) - shape.anchor;
            touch(normal, depth, shape.spin * (arm.y * normal.x - arm.x * normal.z));
        }
    });
}

float CollisionWorld::overlap(std::uint32_t prop, const glm::vec3& centre, float radius) const
{
    return std::max(touchOf(m_props[prop], centre, radius).depth, 0.0f);
}

float CollisionWorld::overlap(std::uint32_t prop, sf::Vector2f position, const Body& body) const
{
    const Shape&    shape = m_props[prop];
    const glm::vec2 point(position.x, position.y);
    const float     rise = shape.riseAt(point);
    if (body.feet >= shape.top + rise || body.head <= shape.bottom + rise) return 0.0f;
    return glm::length(separation(shape, point, body.radius));
}

void CollisionWorld::slice(const Ellipsoid& e, const Body& body, std::vector<Shape>& shapes)
{
    // Surface points are centre + semiAxes * u for unit vectors u; their height is centre.y + dot(row, u)
    const glm::vec3 row(e.semiAxes[0].y, e.semiAxes[1].y, e.semiAxes[2].y);
    const float halfHeight = glm::length(row);
    if (e.centre.y + halfHeight <= body.feet || e.centre.y - halfHeight >= body.head) return;

    // Heights within the ellipsoid that the body also covers, relative to the centre
    const float low  = std::max(body.feet - e.centre.y, -halfHeight);
    const float high = std::min(body.head - e.centre.y,  halfHeight);

    Shape shape;
    shape.bottom = body.feet;
    shape.top    = body.head;

    const glm::vec3 lengths(glm::length(e.semiAxes[0]), glm::length(e.semiAxes[1]), glm::length(e.semiAxes[2]));
    const float radius = lengths.x;
    if (glm::all(glm::lessThan(glm::abs(lengths - radius), glm::vec3(radius * 0.001f))))
    {
        // A sphere is widest at the height nearest its centre
        const float height = glm::clamp(0.0f, low, high);
        shape.outline = { { e.centre.x, e.centre.z } };
        shape.margin  = std::sqrt(std::max(radius * radius - height * height, 0.0f));
        shapes.push_back(std::move(shape));
        return;
    }

    // Otherwise find the furthest point of the slice in each of a ring of directions
    constexpr int   DIRECTIONS  = 48;
    constexpr float MIN_SPACING = 0.0005f;
    for (int i = 0; i < DIRECTIONS; ++i)
    {
        const float angle = glm::two_pi<float>() * static_cast<float>(i) / DIRECTIONS;
        const glm::vec3 towards = glm::transpose(e.semiAxes) * glm::vec3(std::cos(angle), 0.0f, std::sin(angle));

        glm::vec3 u = glm::normalize(towards);
        const float height = glm::dot(row, u);
        if (height < low || height > high)
        {
            // That point is above the head or below the feet, so take the best one on the cut itself
            const glm::vec3 vertical = row / halfHeight;
            const float     along    = glm::clamp(height, low, high) / halfHeight;
            const glm::vec3 level    = towards - vertical * glm::dot(towards, vertical);
            const float     length   = glm::length(level);
            u = vertical * along;
            if (length > 0.0f) u += level * (std::sqrt(std::max(1.0f - along * along, 0.0f)) / length);
        }

        const glm::vec3 p = e.centre + e.semiAxes * u;
        const glm::vec2 corner(p.x, p.z);
        const auto apart = [&](glm::vec2 other) { return glm::distance(corner, other) > MIN_SPACING; };
        if (shape.outline.empty() || (apart(shape.outline.back()) && apart(shape.outline.front())))
            shape.outline.push_back(corner);
    }
    shapes.push_back(std::move(shape));
}

template <typename Visit>
void CollisionWorld::forEachCell(glm::vec2 min, glm::vec2 max, Visit&& visit)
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

CollisionWorld::Shape CollisionWorld::makeShape(const ModelCollider& shape, const ModelInstance& instance)
{
    const glm::vec3 origin(instance.positionAndScale);
    const float     scale = instance.positionAndScale.w;
    const glm::quat rotation(instance.rotation.w, instance.rotation.x, instance.rotation.y, instance.rotation.z);

    Shape world;
    world.bottom = origin.y + shape.bottom * scale;
    world.top    = origin.y + shape.top * scale;
    const float stretch = instance.stretchAndRise.x;
    const glm::vec3 along = rotation * glm::vec3(1.0f, 0.0f, 0.0f);
    world.slope  = glm::vec2(along.x, along.z) * (instance.stretchAndRise.y / stretch);
    world.anchor = { origin.x, origin.z };
    for (const glm::vec2& corner : shape.outline)
    {
        const glm::vec3 p = origin + rotation * glm::vec3(corner.x * stretch, 0.0f, corner.y) * scale;
        world.outline.emplace_back(p.x, p.z);

        const float rise = glm::dot(world.slope, world.outline.back() - world.anchor);
        world.riseLimits = { std::min(world.riseLimits.x, rise), std::max(world.riseLimits.y, rise) };
    }

    return world;
}

template <typename Visit>
void CollisionWorld::forEachCellOf(const Shape& shape, Visit&& visit)
{
    glm::vec2 min(std::numeric_limits<float>::max()), max(-std::numeric_limits<float>::max());
    for (const glm::vec2& corner : shape.outline)
    {
        min = glm::min(min, corner);
        max = glm::max(max, corner);
    }
    forEachCell(min, max, visit);
}

std::uint32_t CollisionWorld::addProp(const ModelCollider& shape, const ModelInstance& instance)
{
    auto index = static_cast<std::uint32_t>(m_props.size());
    if (m_freeProps.empty()) m_props.emplace_back();
    else
    {
        index = m_freeProps.back();
        m_freeProps.pop_back();
    }
    m_props[index] = makeShape(shape, instance);
    forEachCellOf(m_props[index], [&](std::uint64_t cell) { m_cells[cell].push_back(index); });
    return index;
}

void CollisionWorld::removeProp(std::uint32_t prop)
{
    forEachCellOf(m_props[prop], [&](std::uint64_t cell)
    {
        const auto it = m_cells.find(cell);
        std::erase(it->second, prop);
        if (it->second.empty()) m_cells.erase(it);
    });
    m_props[prop] = {};
    m_freeProps.push_back(prop);
}

void CollisionWorld::moveProp(std::uint32_t prop, const ModelCollider& shape, const ModelInstance& instance, float spin)
{
    forEachCellOf(m_props[prop], [&](std::uint64_t cell) { std::erase(m_cells[cell], prop); });
    m_props[prop] = makeShape(shape, instance);
    m_props[prop].spin = spin;
    forEachCellOf(m_props[prop], [&](std::uint64_t cell) { m_cells[cell].push_back(prop); });
}

bool CollisionWorld::pushOut(glm::vec2& position, const Body& body, const std::vector<Shape>& movers,
                             glm::vec2& velocity) const
{
    // Leaving one shape can mean entering its neighbour, so repeat until nothing moves
    constexpr int   MAX_PASSES = 16;
    constexpr float TOUCHING   = 0.002f;

    for (int pass = 0; pass < MAX_PASSES; ++pass)
    {
        bool moved = false;
        const auto leave = [&](const Shape& shape)
        {
            const float rise = shape.riseAt(position);
            if (body.feet >= shape.top + rise || body.head <= shape.bottom + rise) return;

            const glm::vec2 push = separation(shape, position, body.radius);
            const float distance = glm::length(push);
            if (distance <= TOUCHING) return;

            position += push;
            moved = true;
            const glm::vec2 outward = push / distance;
            velocity -= outward * std::min(glm::dot(velocity, outward), 0.0f);
        };

        forEachCell(position - body.radius, position + body.radius, [&](std::uint64_t cell)
        {
            const auto it = m_cells.find(cell);
            if (it == m_cells.end()) return;
            for (const std::uint32_t index : it->second) leave(m_props[index]);
        });
        for (const Shape& mover : movers) leave(mover);

        if (!moved) return true;
    }
    return false;
}

sf::Vector2f CollisionWorld::slide(sf::Vector2f from, sf::Vector2f to, float dt, const Body& body,
                                   glm::vec3& velocity) const
{
    if (m_props.empty() && m_movers.empty()) return to;

    std::vector<Shape> movers;
    for (const Ellipsoid& mover : m_movers) slice(mover, body, movers);

    glm::vec2 position(from.x, from.y);
    glm::vec2 flatVelocity(velocity.x, velocity.z);
    glm::vec2 move = glm::vec2(to.x, to.y) - position;
    const float maxStep = body.radius * 0.5f;

    // Something may have moved into the body, or the body may have dropped onto something
    glm::vec2 clear = position, ignored(0.0f);
    if (!pushOut(clear, body, movers, ignored)) return to; // Wedged: walk out freely, or it could never leave

    constexpr float EASE_SPEED = 4.0f; // Metres per second
    const glm::vec2 out      = clear - position;
    const float     distance = glm::length(out);
    if (distance > EASE_SPEED * dt)
    {
        const glm::vec2 outward = out / distance;
        move         -= outward * std::min(glm::dot(move, outward), 0.0f);
        flatVelocity -= outward * std::min(glm::dot(flatVelocity, outward), 0.0f);
        if (glm::length(move) > maxStep) move = glm::normalize(move) * maxStep;
        position += outward * (EASE_SPEED * dt) + move;
    }
    else
    {
        position = clear;

        // Short steps, so that a slow frame cannot carry the body through something thin
        const int       steps = std::max(1, static_cast<int>(std::ceil(glm::length(move) / maxStep)));
        const glm::vec2 step  = move / static_cast<float>(steps);
        for (int i = 0; i < steps; ++i)
        {
            glm::vec2 next = position + step;
            if (!pushOut(next, body, movers, flatVelocity))
            {
                // Too tight a gap to stand in, so stop short of it
                flatVelocity = glm::vec2(0.0f);
                break;
            }
            position = next;
        }
    }

    velocity.x = flatVelocity.x;
    velocity.z = flatVelocity.y;
    return { position.x, position.y };
}
