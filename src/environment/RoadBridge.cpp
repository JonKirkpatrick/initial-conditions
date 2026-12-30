#include "environment/RoadBridge.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <fstream>
#include <glm/gtc/constants.hpp>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace {

// Metres, unless it says otherwise
constexpr float WIDE = 4.0f;           // From this width on it carries cars, as in Landfall
constexpr float SLAB = 0.3f;           // From the top of the deck to the bottom of the slab that lies on the girders
constexpr float PARAPET = 0.75f;       // Height of the concrete beside the road
constexpr float RAIL_TOP = 1.05f;
constexpr float SAME_DECK = 1.3f;      // Two decks no further apart in height than this belong together
constexpr float ABUTMENT = 1.5f;       // Of the bridge that is solid at an end on land
constexpr float UNDERGROUND = 1.0f;    // How far everything goes on into the ground
constexpr float STEP_DOWN = 1.0f;     // Lower than this it needs no railing at an end
constexpr float LONGEST_RAMP = 40.0f;
constexpr float CAR_SLOPE = 0.1f, STEEP_CAR_SLOPE = 0.2f, PATH_SLOPE = 0.33f; // Metres down per metre

glm::vec2 flat(const glm::vec3& v) { return { v.x, v.z }; }
glm::vec2 rightOf(glm::vec2 way) { return { -way.y, way.x }; }

/// Metres from a place to a line seen from above, and the height of the line there. Nothing beyond its ends.
std::optional<std::pair<float, float>> beside(const std::vector<glm::vec3>& points, glm::vec2 place)
{
    std::optional<std::pair<float, float>> best;
    for (std::size_t i = 0; i + 1 < points.size(); ++i)
    {
        const glm::vec2 from = flat(points[i]), way = flat(points[i + 1]) - from;
        const float raw = glm::dot(place - from, way) / std::max(glm::dot(way, way), 1.0e-6f);
        if ((i == 0 && raw < 0.0f) || (i + 2 == points.size() && raw > 1.0f)) continue;
        const float share = std::clamp(raw, 0.0f, 1.0f), distance = glm::distance(place, from + way * share);
        if (!best || distance < best->first) best = { distance, glm::mix(points[i].y, points[i + 1].y, share) };
    }
    return best;
}

/// Whether another bridge goes on from an end of one.
bool meetsAnother(const std::vector<RoadBridgeLine>& all, std::size_t index, const glm::vec3& end)
{
    constexpr float TOUCHING = 1.5f;
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (i == index) continue;
        for (const glm::vec3& p : all[i].points)
            if (glm::distance(flat(p), flat(end)) < TOUCHING && std::abs(p.y - end.y) < SAME_DECK) return true;
        const auto there = beside(all[i].points, flat(end));
        if (there && there->first < TOUCHING && std::abs(there->second - end.y) < SAME_DECK) return true;
    }
    return false;
}

/// Whether a place lies on the deck of another bridge, at a height that `counts`.
template <typename Counts>
bool isOnAnother(const std::vector<RoadBridgeLine>& all, std::size_t index, glm::vec2 place, Counts&& counts)
{
    for (std::size_t i = 0; i < all.size(); ++i)
    {
        if (i == index) continue;
        const auto there = beside(all[i].points, place);
        if (there && there->first < all[i].width / 2.0f && counts(there->second)) return true;
    }
    return false;
}

/// Puts a mesh together from faces, with sharp edges.
class Builder {
public:
    explicit Builder(RoadBridge::Mesh& mesh) : m_mesh(mesh) {}

    void quad(const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, const glm::vec3& d, RoadBridge::Surface surface)
    {
        const glm::vec3 across = glm::cross(c - a, d - b);
        const float     area   = glm::length(across);
        if (area < 1.0e-6f) return;
        const glm::vec3 normal = across / area;
        add({ a, b, c, d }, { normal, normal, normal, normal }, surface);
    }

    /// A bar between two cross-sections, each given as lower left, lower right, upper right, upper left.
    void bar(const std::array<glm::vec3, 4>& from, const std::array<glm::vec3, 4>& to, RoadBridge::Surface surface, bool caps)
    {
        for (int i = 0; i < 4; ++i)
        {
            const int next = (i + 1) % 4;
            quad(from[i], to[i], to[next], from[next], surface);
        }
        if (!caps) return;
        quad(from[0], from[1], from[2], from[3], surface);
        quad(to[3], to[2], to[1], to[0], surface);
    }

    /// An upright round column.
    void column(glm::vec2 at, float radius, float bottom, float top, RoadBridge::Surface surface)
    {
        constexpr int SIDES = 10;
        for (int i = 0; i < SIDES; ++i)
        {
            const auto out = [](int side)
            {
                const float angle = glm::two_pi<float>() * static_cast<float>(side) / SIDES;
                return glm::vec3(std::cos(angle), 0.0f, std::sin(angle));
            };
            const glm::vec3 a = out(i), b = out(i + 1), low(at.x, bottom, at.y), high(at.x, top, at.y);
            add({ low + a * radius, high + a * radius, high + b * radius, low + b * radius }, { a, a, b, b }, surface);
        }
    }

private:
    void add(const std::array<glm::vec3, 4>& corners, const std::array<glm::vec3, 4>& normals, RoadBridge::Surface surface)
    {
        const auto first = static_cast<std::uint32_t>(m_mesh.vertices.size());
        for (int i = 0; i < 4; ++i)
            m_mesh.vertices.push_back({ corners[i] - m_mesh.origin, normals[i], static_cast<std::uint32_t>(surface) });
        for (const std::uint32_t corner : { 0u, 1u, 2u, 0u, 2u, 3u }) m_mesh.indices.push_back(first + corner);
    }

    RoadBridge::Mesh& m_mesh;
};

} // namespace

RoadBridge::RoadBridge(const std::vector<RoadBridgeLine>& all, std::size_t index, const Surroundings& land)
    : m_roadHalf(all[index].width / 2.0f),
      m_isWide(all[index].width >= WIDE),
      m_paved(all[index].paved),
      m_lift(0.004f * static_cast<float>(index % 5))
{
    m_halfWidth = m_roadHalf + (m_isWide ? 0.5f : 0.15f);
    m_thickness = m_isWide ? 1.0f : 0.45f;

    // Short pieces, so that it bends and its railings have posts
    const float longest = m_isWide ? 4.0f : 2.0f;
    const std::vector<glm::vec3>& points = all[index].points;
    m_nodes.push_back({ .at = points.front() });
    for (std::size_t i = 1; i < points.size(); ++i)
    {
        const glm::vec3 from = points[i - 1], to = points[i];
        const float length = glm::distance(flat(from), flat(to));
        if (length < 0.05f) continue;
        const int pieces = std::max(1, static_cast<int>(std::ceil(length / longest - 0.01f)));
        for (int piece = 1; piece <= pieces; ++piece)
            m_nodes.push_back({ .at = glm::mix(from, to, static_cast<float>(piece) / static_cast<float>(pieces)) });
    }

    for (const bool atEnd : { false, true })
    {
        m_grounded[atEnd] = !meetsAnother(all, index, atEnd ? points.back() : points.front());
        if (m_grounded[atEnd]) addRamp(atEnd, land);
    }

    for (std::size_t i = 0; i < m_nodes.size(); ++i)
    {
        Node& node = m_nodes[i];
        const glm::vec2 before = wayOf(i == 0 ? 0 : i - 1), after = wayOf(std::min(i, m_nodes.size() - 2));
        const glm::vec2 way = glm::normalize(before + after);
        node.side  = rightOf(way) / std::max(glm::dot(way, after), 0.7f);
        node.along = i == 0 ? 0.0f : m_nodes[i - 1].along + glm::distance(flat(node.at), flat(m_nodes[i - 1].at));
        node.ground = std::numeric_limits<float>::max();
        for (const float across : { -1.0f, 0.0f, 1.0f })
        {
            const glm::vec2 place = flat(node.at) + node.side * (m_halfWidth * across);
            node.ground = std::min(node.ground, land.height(place.x, place.y));
        }
    }

    // No railing where one drives over to another bridge
    for (std::size_t i = 0; i + 1 < m_nodes.size(); ++i)
        for (const float side : { -1.0f, 1.0f })
        {
            const glm::vec3 middle = (m_nodes[i].at + m_nodes[i + 1].at) / 2.0f;
            const glm::vec2 place  = flat(middle) + rightOf(wayOf(i)) * (m_halfWidth * side);
            m_rails.push_back(!isOnAnother(all, index, place, [&](float height) { return std::abs(height - middle.y) < SAME_DECK; }));
        }

    // Nor a scrap of one between two such places
    constexpr float SHORTEST_RAIL = 10.0f;
    for (const std::size_t side : { 0u, 1u })
        for (std::size_t from = 0; from + 1 < m_nodes.size();)
        {
            std::size_t to = from;
            while (to + 1 < m_nodes.size() && m_rails[to * 2 + side]) ++to;
            const bool isWhole = from == 0 && to + 1 == m_nodes.size();
            if (!isWhole && m_nodes[to].along - m_nodes[from].along < SHORTEST_RAIL)
                for (std::size_t i = from; i < to; ++i)
                    if (m_nodes[i].at.y - m_nodes[i].ground < STEP_DOWN || from > 0) m_rails[i * 2 + side] = false;
            from = to + 1;
        }

    addColumns(all, index, land);

    m_low  = glm::vec3(std::numeric_limits<float>::max());
    m_high = glm::vec3(std::numeric_limits<float>::lowest());
    for (const Node& node : m_nodes)
    {
        const glm::vec3 around(m_halfWidth * 1.5f, 0.0f, m_halfWidth * 1.5f);
        m_low  = glm::min(m_low, glm::vec3(node.at.x, std::min(node.ground, node.at.y - m_thickness) - UNDERGROUND, node.at.z) - around);
        m_high = glm::max(m_high, glm::vec3(node.at.x, node.at.y + RAIL_TOP + 0.1f, node.at.z) + around);
    }
}

glm::vec2 RoadBridge::wayOf(std::size_t segment) const
{
    return glm::normalize(flat(m_nodes[segment + 1].at) - flat(m_nodes[segment].at));
}

void RoadBridge::addRamp(bool atEnd, const Surroundings& land)
{
    const glm::vec3 end = atEnd ? m_nodes.back().at : m_nodes.front().at;
    const glm::vec2 out = atEnd ? wayOf(m_nodes.size() - 2) : -wayOf(0);

    struct Way {
        glm::vec2 direction{ 0.0f };
        float     length = LONGEST_RAMP, slope = 0.0f;
        float     cost   = std::numeric_limits<float>::max();
    } best;
    const auto tryWay = [&](float degrees, float slope)
    {
        const float angle = glm::radians(degrees);
        Way way{ .direction = glm::mat2(std::cos(angle), std::sin(angle), -std::sin(angle), std::cos(angle)) * out, .slope = slope };
        bool isInTheWay = false, arrives = false;
        for (float past = 1.0f; past <= LONGEST_RAMP && !arrives; past += 1.0f)
        {
            const glm::vec2 place = flat(end) + way.direction * past;
            way.length = past;
            arrives    = land.height(place.x, place.y) >= end.y - slope * past - 0.05f;
            isInTheWay = isInTheWay || land.toRoad(place.x, place.y) < -m_roadHalf - 1.0f; // Wider than the path that goes on from here
        }
        way.cost = way.length + (degrees != 0.0f ? 2.0f : 0.0f) + (isInTheWay && !m_isWide ? 50.0f : 0.0f) + (arrives ? 0.0f : 200.0f);
        if (way.cost < best.cost) best = way;
    };

    if (m_isWide)
    {
        tryWay(0.0f, CAR_SLOPE);
        if (best.cost > LONGEST_RAMP) tryWay(0.0f, STEEP_CAR_SLOPE);
    }
    else
        for (const float degrees : { 0.0f, -45.0f, 45.0f, -90.0f, 90.0f }) tryWay(degrees, PATH_SLOPE);

    const int pieces = std::max(1, static_cast<int>(std::ceil(best.length / (m_isWide ? 4.0f : 2.0f) - 0.01f)));
    for (int piece = 1; piece <= pieces; ++piece)
    {
        const float past = best.length * static_cast<float>(piece) / static_cast<float>(pieces);
        const Node  node{ .at = { end.x + best.direction.x * past, end.y - best.slope * past, end.z + best.direction.y * past }, .isRamp = true };
        m_nodes.insert(atEnd ? m_nodes.end() : m_nodes.begin(), node);
    }
}

bool RoadBridge::isMassive(std::size_t segment) const
{
    const Node& a = m_nodes[segment], &b = m_nodes[segment + 1];
    if (a.isRamp || b.isRamp) return true;
    // The first piece of the span. Beyond an end on land there is always a ramp
    const float middle = (a.along + b.along) / 2.0f;
    float first = 0.0f, last = length();
    for (std::size_t i = 0; i < m_nodes.size(); ++i)
        if (!m_nodes[i].isRamp) { first = m_nodes[i].along; break; }
    for (std::size_t i = m_nodes.size(); i-- > 0;)
        if (!m_nodes[i].isRamp) { last = m_nodes[i].along; break; }
    return (m_grounded[0] && middle - first < ABUTMENT) || (m_grounded[1] && last - middle < ABUTMENT);
}

void RoadBridge::addColumns(const std::vector<RoadBridgeLine>& all, std::size_t index, const Surroundings& land)
{
    const float apart  = m_isWide ? 26.0f : m_paved ? 18.0f : 6.0f;
    const float radius = m_isWide ? 0.5f : m_paved ? 0.3f : 0.12f;
    const float clear  = m_isWide ? 1.5f : 1.0f; // Metres from the edge of a road below
    const float across = m_isWide ? std::max(m_roadHalf / 2.0f, 1.2f) : m_paved ? 0.0f : m_halfWidth - 0.25f;
    const float room   = m_thickness + 0.4f;     // Closer to the ground it needs none
    const float under  = m_thickness + (m_isWide ? 0.7f : 0.0f);

    const auto standAt = [&](std::size_t i) -> bool
    {
        const Node& node = m_nodes[i];
        if (node.isRamp) return false;
        const glm::vec2 side = glm::normalize(node.side);
        std::vector<Column> columns;
        for (const float to : { -1.0f, 1.0f })
        {
            const glm::vec2 place = flat(node.at) + side * (across * to);
            const float ground = land.height(place.x, place.y);
            if (node.at.y - ground < room) return false;
            if (land.toRoad(place.x, place.y) < clear + radius) return false;
            if (isOnAnother(all, index, place, [&](float height) { return height < node.at.y - SAME_DECK; })) return false;
            columns.push_back({ place, radius, ground - UNDERGROUND, node.at.y - std::min(under, node.at.y - ground) });
            if (across == 0.0f) break;
        }
        m_columns.insert(m_columns.end(), columns.begin(), columns.end());
        if (m_isWide) m_caps.push_back({ node.at - glm::vec3(0.0f, under, 0.0f), rightOf(side) * -1.0f, across + radius + 0.4f });
        return true;
    };

    const int spans = static_cast<int>(std::ceil(length() / apart - 0.2f));
    for (int support = 1; support < spans; ++support)
    {
        // At the nearest place that is free
        const float wanted = length() * static_cast<float>(support) / static_cast<float>(spans), most = apart * 0.35f;
        std::vector<std::pair<float, std::size_t>> places;
        for (std::size_t i = 1; i + 1 < m_nodes.size(); ++i)
            if (const float off = std::abs(m_nodes[i].along - wanted); off < most) places.emplace_back(off, i);
        std::ranges::sort(places);
        for (const auto& [off, i] : places)
            if (standAt(i)) break;
    }
}

RoadBridge::Nearest RoadBridge::nearestTo(glm::vec2 place) const
{
    Nearest best{ 0, 0.0f, std::numeric_limits<float>::max(), false };
    for (std::size_t i = 0; i + 1 < m_nodes.size(); ++i)
    {
        const glm::vec2 from = flat(m_nodes[i].at), way = flat(m_nodes[i + 1].at) - from;
        const float raw = glm::dot(place - from, way) / glm::dot(way, way), share = std::clamp(raw, 0.0f, 1.0f);
        const float distance = glm::distance(place, from + way * share);
        if (distance < best.distance)
            best = { i, share, distance, (i == 0 && raw < 0.0f) || (i + 2 == m_nodes.size() && raw > 1.0f) };
    }
    return best;
}

float RoadBridge::heightOf(const Nearest& nearest) const
{
    return glm::mix(m_nodes[nearest.segment].at.y, m_nodes[nearest.segment + 1].at.y, nearest.share);
}

std::optional<Bridge::Deck> RoadBridge::deckAt(glm::vec2 place) const
{
    if (place.x < m_low.x || place.y < m_low.z || place.x > m_high.x || place.y > m_high.z) return std::nullopt;
    const Nearest nearest = nearestTo(place);
    if (nearest.isPast || nearest.distance > m_halfWidth) return std::nullopt;

    const Node& a = m_nodes[nearest.segment], &b = m_nodes[nearest.segment + 1];
    const glm::vec2 way = wayOf(nearest.segment);
    const float slope = (b.at.y - a.at.y) / (b.along - a.along);
    return Bridge::Deck{ heightOf(nearest), glm::normalize(glm::vec3(-slope * way.x, 1.0f, -slope * way.y)) };
}

float RoadBridge::heightBeside(glm::vec2 place) const { return heightOf(nearestTo(place)); }

float RoadBridge::toEdge(glm::vec2 place, float most) const
{
    if (place.x < m_low.x - most || place.y < m_low.z - most || place.x > m_high.x + most || place.y > m_high.z + most) return most;
    return std::min(nearestTo(place).distance - m_halfWidth, most);
}

RoadBridge::Mesh RoadBridge::mesh() const
{
    Mesh mesh{ .origin = m_nodes[m_nodes.size() / 2].at, .vertices = {}, .indices = {} };
    Builder builder(mesh);

    const auto at = [&](const Node& node, float across, float above)
    {
        const glm::vec2 place = flat(node.at) + node.side * across;
        return glm::vec3(place.x, node.at.y + above + m_lift, place.y);
    };
    const auto section = [&](const Node& node, float left, float right, float low, float high)
    {
        return std::array{ at(node, left, low), at(node, right, low), at(node, right, high), at(node, left, high) };
    };

    for (std::size_t i = 0; i + 1 < m_nodes.size(); ++i)
    {
        const Node& a = m_nodes[i], &b = m_nodes[i + 1];
        const bool isLast = i + 2 == m_nodes.size(), caps = i == 0 || isLast;
        const auto bar = [&](float left, float right, float low, float high, Surface surface, bool withCaps)
        {
            builder.bar(section(a, left, right, low, high), section(b, left, right, low, high), surface, withCaps);
        };

        // What one walks on, over a slab, over what carries it
        if (m_paved)
            builder.quad(at(a, -m_halfWidth, 0.0f), at(a, m_halfWidth, 0.0f), at(b, m_halfWidth, 0.0f), at(b, -m_halfWidth, 0.0f), Asphalt);
        else
        {
            constexpr float PLANK = 0.4f;
            const int planks = std::max(1, static_cast<int>(std::lround((b.along - a.along) / PLANK)));
            for (int plank = 0; plank < planks; ++plank)
            {
                const float from = static_cast<float>(plank) / static_cast<float>(planks), to = static_cast<float>(plank + 1) / static_cast<float>(planks);
                const auto between = [&](float share, float across) { return glm::mix(at(a, across, 0.0f), at(b, across, 0.0f), share); };
                builder.quad(between(from, -m_halfWidth), between(from, m_halfWidth), between(to, m_halfWidth), between(to, -m_halfWidth),
                             plank % 2 == 0 ? Planks : DarkPlanks);
            }
        }
        const Surface body = m_paved ? Concrete : Wood;
        const float   slab = m_paved ? SLAB : 0.08f;
        if (isMassive(i))
        {
            const auto down = [&](const Node& node) { return std::min(node.ground - node.at.y, 0.0f) - UNDERGROUND; };
            builder.bar(section(a, -m_halfWidth, m_halfWidth, down(a), -0.01f), section(b, -m_halfWidth, m_halfWidth, down(b), -0.01f), body, true);
        }
        else
        {
            bar(-m_halfWidth, m_halfWidth, -slab, -0.01f, body, caps);
            if (m_isWide)
            {
                const float in = std::max(m_halfWidth - 1.0f, m_halfWidth * 0.6f);
                bar(-in, in, -m_thickness, -slab, Girder, true);
            }
            else
                for (const float side : { -1.0f, 1.0f })
                {
                    const float middle = side * (m_halfWidth - 0.25f);
                    bar(middle - 0.1f, middle + 0.1f, -m_thickness, -slab, m_paved ? Girder : Wood, caps);
                }
        }

        for (const int side : { 0, 1 })
        {
            if (!m_rails[i * 2 + side]) continue;
            const float   out    = side == 0 ? -1.0f : 1.0f;
            const Surface rail   = m_paved ? Rail : Wood;
            const float   middle = out * (m_isWide ? m_roadHalf + 0.3f : m_halfWidth - 0.07f);
            const float   foot   = m_isWide ? PARAPET : 0.0f;
            const auto isOpen = [&](std::size_t segment) { return segment + 1 >= m_nodes.size() || !m_rails[segment * 2 + side]; };
            const bool begins = i == 0 || isOpen(i - 1), ends = isOpen(i + 1);
            if (m_isWide)
            {
                const float inner = out * (m_roadHalf + 0.1f), outer = out * (m_halfWidth + 0.02f);
                bar(std::min(inner, outer), std::max(inner, outer), -0.35f, PARAPET, Concrete, begins || ends);
            }
            else
                for (const float height : { 0.35f, 0.65f }) bar(middle - 0.03f, middle + 0.03f, height, height + 0.06f, rail, begins || ends);
            bar(middle - 0.05f, middle + 0.05f, RAIL_TOP - 0.09f, RAIL_TOP, rail, begins || ends);

            const auto post = [&](const Node& node, glm::vec2 way)
            {
                const glm::vec3 along = glm::vec3(way.x, 0.0f, way.y) * 0.04f;
                std::array<glm::vec3, 4> from = section(node, middle - 0.04f, middle + 0.04f, foot, RAIL_TOP - 0.09f), to = from;
                for (glm::vec3& corner : from) corner -= along;
                for (glm::vec3& corner : to) corner += along;
                builder.bar(from, to, rail, false);
            };
            post(a, wayOf(i));
            if (ends) post(b, wayOf(i));
        }
    }

    for (const Column& column : m_columns)
        builder.column(column.at, column.radius, column.bottom, column.top + 0.05f, m_paved ? Concrete : Wood);
    for (const Cap& cap : m_caps)
    {
        const glm::vec3 side = glm::vec3(rightOf(cap.way).x, 0.0f, rightOf(cap.way).y) * cap.halfLength;
        const glm::vec3 along = glm::vec3(cap.way.x, 0.0f, cap.way.y) * 0.6f, up(0.0f, 0.72f, 0.0f);
        const auto end = [&](const glm::vec3& middle) { return std::array{ middle - side, middle + side, middle + side + up, middle - side + up }; };
        builder.bar(end(cap.middle - along), end(cap.middle + along), Concrete, true);
    }
    return mesh;
}

std::vector<RoadBridge::Solid> RoadBridge::solids() const
{
    std::vector<Solid> solids;
    for (std::size_t i = 0; i + 1 < m_nodes.size(); ++i)
    {
        const Node& a = m_nodes[i], &b = m_nodes[i + 1];
        const glm::vec2 way = wayOf(i);
        const float length = b.along - a.along, rise = (b.at.y - a.at.y) / length;
        const ModelInstance place = ModelInstance::make(a.at, glm::angleAxis(std::atan2(-way.y, way.x), glm::vec3(0.0f, 1.0f, 0.0f)), 1.0f, 1.0f, rise);
        const auto box = [&](float left, float right, float bottom, float top)
        {
            constexpr float OVER = 0.05f; // So that no gaps open in a bend
            solids.push_back({ { .outline = { { -OVER, left }, { length + OVER, left }, { length + OVER, right }, { -OVER, right } }, .bottom = bottom, .top = top, .hull = {} }, place });
        };

        // Its top stays below that of the deck, so that nothing on the bridge touches it
        const float ground = std::min({ a.ground - a.at.y, b.ground - b.at.y, 0.0f });
        box(-m_halfWidth, m_halfWidth, isMassive(i) ? std::min(ground, -m_thickness) - UNDERGROUND : -m_thickness, -SLAB);
        const float inner = m_isWide ? m_roadHalf + 0.1f : m_halfWidth - 0.15f;
        if (m_rails[i * 2])     box(-m_halfWidth, -inner, -SLAB, RAIL_TOP);
        if (m_rails[i * 2 + 1]) box(inner, m_halfWidth, -SLAB, RAIL_TOP);
    }

    const glm::quat upright(1.0f, 0.0f, 0.0f, 0.0f);
    for (const Column& column : m_columns)
    {
        ModelCollider shape{ .outline = {}, .bottom = column.bottom - column.top, .top = 0.0f, .hull = {} };
        for (int i = 0; i < 8; ++i)
        {
            const float angle = glm::two_pi<float>() * static_cast<float>(i) / 8.0f;
            shape.outline.push_back(glm::vec2(std::cos(angle), std::sin(angle)) * column.radius);
        }
        solids.push_back({ std::move(shape), ModelInstance::make({ column.at.x, column.top, column.at.y }, upright, 1.0f) });
    }
    for (const Cap& cap : m_caps)
    {
        ModelCollider shape{ .outline = { { -0.6f, -cap.halfLength }, { 0.6f, -cap.halfLength }, { 0.6f, cap.halfLength }, { -0.6f, cap.halfLength } },
                             .bottom = 0.0f, .top = 0.7f, .hull = {} };
        solids.push_back({ std::move(shape), ModelInstance::make(cap.middle, glm::angleAxis(std::atan2(-cap.way.y, cap.way.x), glm::vec3(0.0f, 1.0f, 0.0f)), 1.0f) });
    }
    return solids;
}

std::vector<RoadBridgeLine> loadRoadBridges(const std::string& manifest)
{
    std::vector<RoadBridgeLine> bridges;
    std::ifstream file(manifest);
    if (!file.is_open()) return bridges; // The terrain reports it

    try
    {
        std::size_t number = 0;
        const auto json = nlohmann::json::parse(file);
        for (const auto& entry : json.value("bridges", nlohmann::json::array()))
        {
            ++number;
            try
            {
                RoadBridgeLine line{ .name = entry.value("name", ""), .width = entry.at("width"), .paved = entry.value("paved", true), .points = {} };
                for (const auto& point : entry.at("points"))
                {
                    if (!point.is_array() || point.size() != 3) throw std::runtime_error("a point must be [x, height, z]");
                    line.points.emplace_back(point[0].get<float>(), point[1].get<float>(), point[2].get<float>());
                }
                if (line.width < 1.0f) throw std::runtime_error("it must be at least 1 m wide");
                if (line.points.size() < 2 || glm::distance(flat(line.points.front()), flat(line.points.back())) < 1.0f)
                    throw std::runtime_error("it needs two points that are apart");
                bridges.push_back(std::move(line));
            }
            catch (const std::exception& e)
            {
                std::cerr << manifest << ": skipped bridge number " << number << ": " << e.what() << std::endl;
            }
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "Bridges of " << manifest << ": " << e.what() << std::endl;
    }
    return bridges;
}
