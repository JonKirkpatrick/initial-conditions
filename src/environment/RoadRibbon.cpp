#include "environment/RoadRibbon.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <iostream>
#include <limits>
#include <map>
#include <nlohmann/json.hpp>
#include <numeric>

namespace {

// Metres, unless it says otherwise
constexpr float CELL = 16.0f;          // Along each side, to look pieces up by their place
constexpr float SAME = 1.3f;           // Two tops no further apart in height than this belong together
constexpr float LINED = 3.2f;          // Half the width from which a road has a line along its middle
constexpr float BROAD = 8.0f;          // And from which it has two there, and lanes to either side
constexpr float DASH = 3.0f, DASHES = 8.0f, DASH_HALF = 0.17f, DASH_ABOVE = 0.03f;
constexpr float RAILED = 2.2f;         // It gets a railing where the ground beside it is this far below
constexpr float RAIL_HEIGHT = 0.95f, RAIL_RADIUS = 0.2f, RAIL_INSIDE = 0.55f, POSTS = 5.0f, POST_RADIUS = 0.15f;
constexpr float RAIL_BEND = 0.6f;      // Radius in which its ends turn down
constexpr float SHORTEST_RAIL = 14.0f, SHORTEST_GAP = 20.0f;
constexpr float LEGS = 26.0f;          // From one leg to the next
constexpr float LEGGED = 1.2f;         // Less room below it than this needs none
constexpr float UNDERGROUND = 1.2f;    // How far everything goes on into the ground
constexpr int   ROUND = 4;             // Steps of a quarter turn
constexpr float FARTHEST_CUT = 110.0f; // From the middle of a junction
constexpr float FINE = 2.5f;           // Between the vertices on top of a junction

glm::vec2 flat(const glm::vec3& v) { return { v.x, v.z }; }
glm::vec2 rightOf(glm::vec2 way) { return { -way.y, way.x }; }
glm::vec3 upright(glm::vec2 v, float y = 0.0f) { return { v.x, y, v.y }; }
glm::vec3 normalOf(glm::vec2 rise) { return glm::normalize(glm::vec3(-rise.x, 1.0f, -rise.y)); }
glm::vec2 unit(glm::vec2 v) { return v / std::max(glm::length(v), 1.0e-6f); }

/// A place on the outline of a ribbon cut across, with its normal: how far out, and how far up from the top.
struct Profile {
    glm::vec2 at, normal;
};

class Builder {
public:
    explicit Builder(RoadRibbons::Mesh& mesh) : m_mesh(mesh) {}

    void quad(const std::array<glm::vec3, 4>& corners, const std::array<glm::vec3, 4>& normals, RoadRibbons::Surface surface)
    {
        const glm::vec3 facing = glm::cross(corners[2] - corners[0], corners[3] - corners[1]);
        const bool      flips  = glm::dot(facing, normals[0] + normals[1] + normals[2] + normals[3]) < 0.0f;
        const auto      first  = static_cast<std::uint32_t>(m_mesh.vertices.size());
        for (int i = 0; i < 4; ++i)
        {
            m_mesh.vertices.push_back({ corners[i] - m_mesh.origin, normals[i], static_cast<std::uint32_t>(surface) });
            m_mesh.lowest  = glm::min(m_mesh.lowest, corners[i]);
            m_mesh.highest = glm::max(m_mesh.highest, corners[i]);
        }
        for (const std::uint32_t corner : flips ? std::array{ 0u, 2u, 1u, 0u, 3u, 2u } : std::array{ 0u, 1u, 2u, 0u, 2u, 3u })
            m_mesh.indices.push_back(first + corner);
    }

    /// A strip that goes on beyond an edge, a little lower, so that no gap shows where something else joins it.
    void tuck(const glm::vec3& a, const glm::vec3& b, const glm::vec3& normal, const glm::vec3& endNormal, glm::vec2 out, RoadRibbons::Surface surface)
    {
        const auto beyond = [&](const glm::vec3& at, const glm::vec3& up)
        {
            constexpr float WIDE = 0.15f, LOWER = 0.012f;
            return at + glm::vec3(out.x, -(up.x * out.x + up.z * out.y) / up.y, out.y) * WIDE - glm::vec3(0, LOWER, 0);
        };
        quad({ a, b, beyond(b, endNormal), beyond(a, normal) }, { normal, endNormal, endNormal, normal }, surface);
    }

    /// A round bar, wider at one end if need be.
    void bar(const glm::vec3& from, const glm::vec3& to, float radius, float endRadius, int sides, RoadRibbons::Surface surface)
    {
        const glm::vec3 way = glm::normalize(to - from);
        tube(from, to, way, way, radius, endRadius, sides, surface);
    }

    /// The same, cut at its ends across a direction for each, so that the next one goes on without a gap.
    void tube(const glm::vec3& from, const glm::vec3& to, const glm::vec3& way, const glm::vec3& endWay, float radius, float endRadius,
              int sides, RoadRibbons::Surface surface)
    {
        const auto out = [&](const glm::vec3& along, int side)
        {
            // Sideways is level, or for what stands upright, along Z
            const glm::vec3 u = std::hypot(along.x, along.z) > 1.0e-3f ? glm::normalize(glm::vec3(-along.z, 0.0f, along.x)) : glm::vec3(0, 0, 1);
            const float angle = glm::two_pi<float>() * static_cast<float>(side) / static_cast<float>(sides);
            return u * std::cos(angle) + glm::cross(along, u) * std::sin(angle);
        };
        for (int i = 0; i < sides; ++i)
        {
            const glm::vec3 a = out(way, i), b = out(way, i + 1), c = out(endWay, i + 1), d = out(endWay, i);
            quad({ from + a * radius, to + d * endRadius, to + c * endRadius, from + b * radius }, { a, d, c, b }, surface);
        }
    }

private:
    RoadRibbons::Mesh& m_mesh;
};

} // namespace

// Courses

RoadRibbons::Course RoadRibbons::refine(const std::vector<RibbonLine::Point>& p)
{
    Course course;
    const auto put = [&](const glm::vec3& at, const glm::vec3& way, float half, float bank)
    {
        const float level = std::max(glm::length(flat(way)), 1.0e-4f);
        const float along = course.empty() ? 0.0f : course.back().along + glm::distance(flat(course.back().at), flat(at));
        course.push_back({ at + glm::vec3(0, ABOVE, 0), flat(way) / level, half, way.y / level, bank, along });
    };
    const auto wayAt = [&](std::size_t i)
    {
        // Through the points before and after, by how far away each is: the curve that is drawn through all three
        if (i == 0) return (p[1].at - p[0].at) / glm::distance(p[1].at, p[0].at);
        if (i + 1 == p.size()) return (p[i].at - p[i - 1].at) / glm::distance(p[i].at, p[i - 1].at);
        const float before = glm::distance(p[i].at, p[i - 1].at), after = glm::distance(p[i + 1].at, p[i].at);
        return ((p[i].at - p[i - 1].at) / before * after + (p[i + 1].at - p[i].at) / after * before) / (before + after);
    };
    for (std::size_t i = 0; i + 1 < p.size(); ++i)
    {
        const RibbonLine::Point& a = p[i], &b = p[i + 1];
        const float length = glm::distance(a.at, b.at);
        const glm::vec3 leaves = wayAt(i) * length, arrives = wayAt(i + 1) * length;
        const float turn = std::acos(glm::clamp(glm::dot(glm::normalize(leaves), glm::normalize(arrives)), -1.0f, 1.0f));
        const int steps = glm::clamp(static_cast<int>(std::ceil(turn / glm::radians(4.0f))), 1, 6);
        for (int step = 0; step < steps; ++step)
        {
            const float t = static_cast<float>(step) / static_cast<float>(steps), t2 = t * t, t3 = t2 * t;
            put(a.at * (2 * t3 - 3 * t2 + 1) + leaves * (t3 - 2 * t2 + t) + b.at * (3 * t2 - 2 * t3) + arrives * (t3 - t2),
                a.at * (6 * t2 - 6 * t) + leaves * (3 * t2 - 4 * t + 1) + b.at * (6 * t - 6 * t2) + arrives * (3 * t2 - 2 * t),
                glm::mix(a.half, b.half, t), glm::mix(a.bank, b.bank, t));
        }
    }
    put(p.back().at, wayAt(p.size() - 1), p.back().half, p.back().bank);
    return course;
}

RoadRibbons::Node RoadRibbons::nodeAt(const Course& course, float along)
{
    if (along <= course.front().along) return course.front();
    if (along >= course.back().along) return course.back();
    const auto next = std::ranges::upper_bound(course, along, {}, &Node::along);
    const Node& b = *next, &a = *(next - 1);
    const float length = b.along - a.along, t = (along - a.along) / length, t2 = t * t, t3 = t2 * t;
    const glm::vec2 level = glm::mix(flat(a.at), flat(b.at), t);
    return { { level.x, a.at.y * (2 * t3 - 3 * t2 + 1) + a.slope * length * (t3 - 2 * t2 + t) + b.at.y * (3 * t2 - 2 * t3) + b.slope * length * (t3 - t2), level.y },
             unit(glm::mix(a.way, b.way, t)), glm::mix(a.half, b.half, t),
             (a.at.y - b.at.y) * (6 * t2 - 6 * t) / length + a.slope * (3 * t2 - 4 * t + 1) + b.slope * (3 * t2 - 2 * t), glm::mix(a.bank, b.bank, t), along };
}

RoadRibbons::Course RoadRibbons::reversed(const Course& course)
{
    Course back(course.rbegin(), course.rend());
    for (Node& node : back) node.way = -node.way, node.slope = -node.slope, node.bank = -node.bank, node.along = course.back().along - node.along;
    return back;
}

RoadRibbons::Spot RoadRibbons::spotOn(const Node& a, const Node& b, glm::vec2 place)
{
    const glm::vec2 from = flat(a.at), chord = flat(b.at) - from;
    const float     length = std::max(glm::length(chord), 1.0e-4f), raw = glm::dot(place - from, chord) / (length * length), t = glm::clamp(raw, 0.0f, 1.0f);
    const float     t2 = t * t, t3 = t2 * t;
    const glm::vec2 way = unit(glm::mix(a.way, b.way, t)), right = rightOf(way), away = place - from - chord * t;
    const float     distance = glm::length(away), bank = glm::mix(a.bank, b.bank, t);
    const float     slope  = (a.at.y - b.at.y) * (6 * t2 - 6 * t) / length + a.slope * (3 * t2 - 4 * t + 1) + b.slope * (3 * t2 - 2 * t);
    const float     height = a.at.y * (2 * t3 - 3 * t2 + 1) + a.slope * length * (t3 - 2 * t2 + t) + b.at.y * (3 * t2 - 2 * t3) + b.slope * length * (t3 - t2);
    // Beside it as its bank, and beyond its ends straight on
    const glm::vec2 rise = way * slope + right * bank;
    return { distance, glm::mix(a.half, b.half, t), height + glm::dot(rise, away), rise, distance > 1.0e-4f ? away / distance : right };
}

RoadRibbons::Spot RoadRibbons::spotOn(const Course& course, glm::vec2 place)
{
    float       nearest = std::numeric_limits<float>::max();
    std::size_t best = 0;
    for (std::size_t i = 0; i + 1 < course.size(); ++i)
    {
        const glm::vec2 from = flat(course[i].at), chord = flat(course[i + 1].at) - from, gap = place - from;
        const glm::vec2 away = gap - chord * glm::clamp(glm::dot(gap, chord) / std::max(glm::dot(chord, chord), 1.0e-8f), 0.0f, 1.0f);
        if (const float square = glm::dot(away, away); square < nearest) nearest = square, best = i;
    }
    return spotOn(course[best], course[best + 1], place);
}

// Junctions

RoadRibbons::RoadRibbons(std::vector<RibbonLine> lines)
{
    for (RibbonLine& line : lines)
    {
        std::vector<RibbonLine::Point> points; // Without any on top of each other
        for (const RibbonLine::Point& point : line.points)
            if (points.empty() || glm::distance(flat(points.back().at), flat(point.at)) > 0.05f) points.push_back(point);
        if (points.size() > 1) m_lines.push_back({ line.paved, refine(points) });
    }
    if (m_lines.empty()) return;
    meet();

    glm::vec2 low(std::numeric_limits<float>::max()), high(std::numeric_limits<float>::lowest());
    for (int number = 0; number < static_cast<int>(m_lines.size()); ++number)
        for (int i = 0; i + 1 < static_cast<int>(m_lines[number].nodes.size()); ++i) m_pieces.push_back({ number, i });
    const auto boxOf = [&](std::size_t i)
    {
        if (i >= m_pieces.size()) return std::pair{ m_junctions[i - m_pieces.size()].low, m_junctions[i - m_pieces.size()].high };
        const Node& a = m_lines[m_pieces[i].line].nodes[m_pieces[i].node], &b = (&a)[1];
        const float half = std::max(a.half, b.half);
        return std::pair{ glm::min(flat(a.at), flat(b.at)) - half, glm::max(flat(a.at), flat(b.at)) + half };
    };
    const std::size_t count = m_pieces.size() + m_junctions.size();
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto [from, to] = boxOf(i);
        low = glm::min(low, from), high = glm::max(high, to);
    }
    m_corner = low;
    m_cells  = glm::ivec2((high - low) / CELL) + 1;
    const auto visit = [&](auto&& use)
    {
        for (std::size_t i = 0; i < count; ++i)
        {
            const auto [a, b] = boxOf(i);
            const glm::ivec2 from((a - m_corner) / CELL), to((b - m_corner) / CELL);
            for (int z = from.y; z <= to.y; ++z)
                for (int x = from.x; x <= to.x; ++x) use(static_cast<std::size_t>(z) * m_cells.x + x, static_cast<int>(i));
        }
    };
    m_starts.assign(static_cast<std::size_t>(m_cells.x) * m_cells.y + 1, 0);
    visit([&](std::size_t cell, int) { ++m_starts[cell + 1]; });
    std::partial_sum(m_starts.begin(), m_starts.end(), m_starts.begin());
    m_inCell.resize(m_starts.back());
    std::vector<int> next(m_starts.begin(), m_starts.end() - 1);
    visit([&](std::size_t cell, int item) { m_inCell[next[cell]++] = item; });
}

void RoadRibbons::meet()
{
    struct End {
        int  line;
        bool last;
    };
    std::map<std::pair<long, long>, std::vector<End>> places; // In centimetres
    for (int i = 0; i < static_cast<int>(m_lines.size()); ++i)
        for (const bool last : { false, true })
        {
            const glm::vec3& at = last ? m_lines[i].nodes.back().at : m_lines[i].nodes.front().at;
            places[{ std::lround(at.x * 100.0f), std::lround(at.z * 100.0f) }].push_back({ i, last });
        }
    std::vector<std::array<float, 2>> cuts(m_lines.size(), { 0.0f, 0.0f });
    std::erase_if(places, [](const auto& place) { return place.second.size() < 2; });
    for (const auto& [_, ends] : places)
        for (const End& end : ends) m_lines[end.line].meets[end.last] = true;

    std::vector<std::vector<End>> meetings;
    for (const auto& [_, ends] : places)
    {
        Junction junction;
        std::vector<std::pair<float, std::size_t>> order;
        std::vector<Course> arms;
        for (std::size_t i = 0; i < ends.size(); ++i)
        {
            const Stretch& line = m_lines[ends[i].line];
            arms.push_back(ends[i].last ? reversed(line.nodes) : line.nodes);
            if (std::ranges::count(ends, ends[i].line, &End::line) > 1) // Both its ends are here, and they must not be in each other's way
            {
                const float middle = arms.back().back().along * 0.5f;
                std::erase_if(arms.back(), [&](const Node& node) { return node.along > middle; });
            }
            const Node near = nodeAt(arms.back(), std::min(25.0f, arms.back().back().along * 0.5f));
            const glm::vec2 out = flat(near.at) - flat(arms.back().front().at);
            order.emplace_back(std::atan2(out.y, out.x), i);
            junction.paved = junction.paved || line.paved;
        }
        std::ranges::sort(order);
        std::vector<End>& meeting = meetings.emplace_back();
        for (const auto& [angle, i] : order) junction.arms.push_back(std::move(arms[i])), meeting.push_back(ends[i]);
        junction.at = junction.arms.front().front().at;
        m_junctions.push_back(std::move(junction));
    }
    // First as if each had its roads for itself. Where two want more of a road than there is, both get less, by how much they want
    const auto cutAll = [&](const auto& roomOf, const auto& isDone)
    {
        for (std::size_t k = 0; k < m_junctions.size(); ++k)
        {
            if (isDone(meetings[k])) continue;
            std::vector<float> room;
            for (const End& end : meetings[k]) room.push_back(std::min(roomOf(end), FARTHEST_CUT));
            m_junctions[k].isCrowded = !cut(m_junctions[k], room);
            for (std::size_t i = 0; i < room.size(); ++i) cuts[meetings[k][i].line][meetings[k][i].last] = m_junctions[k].cuts[i];
        }
    };
    const auto lengthOf = [&](const End& end) { return m_lines[end.line].nodes.back().along; };
    cutAll([&](const End& end) { return lengthOf(end) - 1.0f; }, [](const auto&) { return false; });
    const auto wanted = cuts;
    const auto isShort = [&](const End& end) { return wanted[end.line][0] + wanted[end.line][1] > lengthOf(end) - 1.0f; };
    cutAll([&](const End& end) { return isShort(end) ? (lengthOf(end) - 1.0f) * wanted[end.line][end.last] / (wanted[end.line][0] + wanted[end.line][1]) : lengthOf(end) - 1.0f - wanted[end.line][!end.last]; },
           [&](const auto& meeting) { return std::ranges::none_of(meeting, isShort); });

    for (Junction& junction : m_junctions)
    {
        m_crowded += junction.isCrowded;
        for (std::size_t i = 0; i < junction.arms.size(); ++i)
        {
            Course& arm = junction.arms[i];
            std::size_t keep = 2;
            while (keep < arm.size() && arm[keep - 1].along < junction.cuts[i] + 12.0f) ++keep;
            arm.resize(keep);
        }
        for (std::size_t i = 0; i < junction.arms.size(); ++i) junction.corners.push_back(corner(junction, i));
        junction.low = junction.high = flat(junction.at);
        for (const auto& corner : junction.corners)
            for (const Rim& rim : corner) junction.low = glm::min(junction.low, rim.at), junction.high = glm::max(junction.high, rim.at);
    }

    // What is left of the roads
    for (std::size_t i = 0; i < m_lines.size(); ++i)
    {
        Course& nodes = m_lines[i].nodes;
        const float from = cuts[i][0], to = nodes.back().along - cuts[i][1];
        Course left;
        left.push_back(nodeAt(nodes, from));
        for (const Node& node : nodes)
            if (node.along > from + 0.3f && node.along < to - 0.3f) left.push_back(node);
        left.push_back(nodeAt(nodes, to));
        nodes = std::move(left);
    }
}

bool RoadRibbons::cut(Junction& junction, const std::vector<float>& room)
{
    const std::size_t count = junction.arms.size();
    const auto clearAt = [&](std::size_t i, float along)
    {
        const Node node = nodeAt(junction.arms[i], along);
        for (std::size_t j = 0; j < count; ++j)
            for (const float side : { -1.0f, 0.0f, 1.0f })
                if (j != i)
                    if (const Spot spot = spotOn(junction.arms[j], flat(node.beside(side * node.half))); spot.distance < spot.half + junction.gap) return false;
        return true;
    };
    for (const float gap : { 9.0f, 7.0f, 5.0f, 3.5f, 2.5f, 1.5f, 1.0f })
    {
        junction.gap = gap;
        junction.cuts.assign(count, 0.0f);
        bool fits = true;
        for (std::size_t i = 0; i < count; ++i)
        {
            // Where a narrow road goes on as a wide one, its edges need some way to get there
            const Node& here = junction.arms[i].front();
            float least = 1.0f;
            for (const Course& other : junction.arms)
                if (glm::dot(other.front().way, here.way) < -0.8f) least = std::max(least, std::abs(other.front().half - here.half) * 2.5f + 2.0f);
            float along = std::min(least, room[i]);
            while (along < room[i] && !clearAt(i, along)) along += 1.0f;
            fits = fits && along < room[i];
            junction.cuts[i] = std::min(along, room[i]);
        }
        if (fits) return true;
    }
    return false;
}

std::vector<RoadRibbons::Rim> RoadRibbons::corner(const Junction& junction, std::size_t arm)
{
    const std::size_t next = (arm + 1) % junction.arms.size();
    const Course& one = junction.arms[arm], &two = junction.arms[next];
    // It follows either edge from the cut for as long as that is clear of the other road
    const auto leaves = [&](const Course& mine, const Course& other, float cut, float side)
    {
        float least = 2.0f;
        if (glm::dot(mine.front().way, other.front().way) < -0.8f) least += std::abs(mine.front().half - other.front().half) * 2.5f;
        float along = cut;
        while (along - 1.0f > least)
        {
            const Node node = nodeAt(mine, along - 1.0f);
            const Spot spot = spotOn(other, flat(node.beside(side * node.half)));
            if (spot.distance < spot.half + junction.gap) break;
            along -= 1.0f;
        }
        return along;
    };
    const float oneCut = junction.cuts[arm], twoCut = junction.cuts[next];
    const float oneLeaves = leaves(one, two, oneCut, 1.0f), twoLeaves = leaves(two, one, twoCut, -1.0f);

    std::vector<Rim> rims;
    const auto follow = [&](const Course& course, float from, float to, float side)
    {
        const int steps = static_cast<int>(std::ceil(std::abs(to - from) / 3.0f));
        for (int i = 0; i <= steps; ++i)
        {
            const Node node = nodeAt(course, steps ? glm::mix(from, to, static_cast<float>(i) / static_cast<float>(steps)) : from);
            rims.push_back({ flat(node.beside(side * node.half)), node.right() * side, flat(node.at), node.half });
        }
    };
    follow(one, oneCut, oneLeaves, 1.0f);
    const Node a = nodeAt(one, oneLeaves), b = nodeAt(two, twoLeaves);
    const glm::vec2 from = flat(a.beside(a.half)), to = flat(b.beside(-b.half)), in = -a.way, out = b.way, gap = to - from;
    const float turn = std::acos(glm::clamp(glm::dot(in, out), -1.0f, 1.0f)), chord = glm::length(gap);
    // As an arc of a circle would, or towards where the two edges would cross if they went straight on
    const float across = in.x * out.y - in.y * out.x;
    float reach = chord * (2.0f / 3.0f) * std::tan(turn / 4.0f) / std::max(std::sin(turn / 2.0f), 1.0e-3f), endReach = reach;
    if (std::abs(across) > 0.2f)
    {
        const float u = (gap.x * out.y - gap.y * out.x) / across, v = (in.x * gap.y - in.y * gap.x) / across;
        if (u > 0.0f && v > 0.0f && u < chord * 2.0f && v < chord * 2.0f) reach = u * 0.6f, endReach = v * 0.6f;
    }
    const glm::vec2 c = from + in * reach, d = to - out * endReach;
    // An even number, so that one of them goes with the very middle of the junction
    const int steps = 2 * glm::clamp(static_cast<int>(std::ceil(std::max(turn / glm::radians(16.0f), chord / 6.0f))), 2, 12);
    for (int i = 1; i < steps; ++i)
    {
        const float t = static_cast<float>(i) / static_cast<float>(steps), s = 1.0f - t;
        const glm::vec2 at  = from * (s * s * s) + c * (3 * s * s * t) + d * (3 * s * t * t) + to * (t * t * t);
        const glm::vec2 way = unit((c - from) * (s * s) + (d - c) * (2 * s * t) + (to - d) * (t * t));
        const Node middle = t < 0.5f ? nodeAt(one, oneLeaves * (1.0f - 2.0f * t)) : nodeAt(two, twoLeaves * (2.0f * t - 1.0f));
        rims.push_back({ at, -rightOf(way), flat(middle.at), glm::mix(a.half, b.half, glm::smoothstep(0.0f, 1.0f, t)) });
    }
    follow(two, twoLeaves, twoCut, -1.0f);
    return rims;
}

RoadRibbons::Hit RoadRibbons::fieldAt(const Junction& junction, glm::vec2 place)
{
    // Every road counts in full on it, and less and less beside it, until it no longer does at the cuts of the others.
    // All lie in one plane where they meet, so what is between them is smooth as well
    float     whole = 0.0f, height = 0.0f;
    glm::vec2 rises(0.0f), change(0.0f), changes(0.0f);
    for (const Course& arm : junction.arms)
    {
        const Spot  spot  = spotOn(arm, place);
        const float t     = glm::clamp((spot.half + junction.gap - spot.distance) / junction.gap, 0.0f, 1.0f);
        const float share = t * t * (3.0f - 2.0f * t) + 1.0e-5f;
        const glm::vec2 less = spot.out * (-6.0f * t * (1.0f - t) / junction.gap); // How the share changes with the place
        whole += share, height += share * spot.height, rises += share * spot.rise;
        change += less, changes += less * spot.height;
    }
    height /= whole;
    return { 0, height, 0.0f, 0.0f, (rises + changes - change * height) / whole, glm::vec2(0.0f) };
}

float RoadRibbons::toOutline(const Junction& junction, glm::vec2 place, Rim& nearest)
{
    float best = std::numeric_limits<float>::max();
    for (const auto& corner : junction.corners)
        for (std::size_t i = 0; i + 1 < corner.size(); ++i)
        {
            const Rim& a = corner[i], &b = corner[i + 1];
            const glm::vec2 side = b.at - a.at;
            const float t = glm::clamp(glm::dot(place - a.at, side) / std::max(glm::dot(side, side), 1.0e-8f), 0.0f, 1.0f);
            const float distance = glm::distance(place, a.at + side * t);
            if (distance < best) best = distance, nearest = { a.at + side * t, unit(glm::mix(a.out, b.out, t)), {}, glm::mix(a.half, b.half, t) };
        }
    return best;
}

std::optional<RoadRibbons::Hit> RoadRibbons::hitOn(const Junction& junction, glm::vec2 place)
{
    if (glm::any(glm::lessThan(place, junction.low)) || glm::any(glm::greaterThan(place, junction.high))) return std::nullopt;
    bool inside = false;
    glm::vec2 before = junction.corners.back().back().at;
    for (const auto& corner : junction.corners)
        for (const Rim& rim : corner)
        {
            if ((rim.at.y > place.y) != (before.y > place.y) && place.x < (before.x - rim.at.x) * (place.y - rim.at.y) / (before.y - rim.at.y) + rim.at.x)
                inside = !inside;
            before = rim.at;
        }
    if (!inside) return std::nullopt;
    Rim rim{};
    const float distance = toOutline(junction, place, rim);
    Hit hit = fieldAt(junction, place);
    hit.inside = distance, hit.half = rim.half, hit.out = rim.out;
    return hit;
}

// What lies where

template <typename Visit>
void RoadRibbons::each(glm::vec2 place, float around, Visit&& visit) const
{
    if (m_starts.empty()) return;
    const glm::vec2  at = place - m_corner;
    const glm::ivec2 from = glm::max(glm::ivec2(glm::floor((at - around) / CELL)), glm::ivec2(0));
    const glm::ivec2 to   = glm::min(glm::ivec2(glm::floor((at + around) / CELL)), m_cells - 1);
    for (int z = from.y; z <= to.y; ++z)
        for (int x = from.x; x <= to.x; ++x)
        {
            const std::size_t cell = static_cast<std::size_t>(z) * m_cells.x + x;
            for (int i = m_starts[cell]; i < m_starts[cell + 1]; ++i) visit(m_inCell[i]);
        }
}

template <typename Visit>
void RoadRibbons::eachAt(glm::vec2 place, Visit&& visit) const
{
    constexpr float LOOP = 40.0f;   // Metres along, from which a road that comes back to a place counts again
    constexpr float OVERLAP = 0.04f; // Metres that a road and a junction share, so that nothing falls through between them
    const int pieces = static_cast<int>(m_pieces.size());
    Spot  nearest{};
    int   line = -1;
    float along = 0.0f;
    const auto finish = [&]
    {
        if (line < 0 || nearest.distance >= nearest.half) return;
        const Stretch& road = m_lines[line];
        const auto beyond = [&](const Node& end, float forward) { return glm::dot(place - flat(end.at), end.way) * forward > OVERLAP && glm::distance(place, flat(end.at)) < end.half * 1.5f; };
        if ((road.meets[0] && beyond(road.nodes.front(), -1.0f)) || (road.meets[1] && beyond(road.nodes.back(), 1.0f))) return;
        visit(Hit{ line, nearest.height, nearest.half - nearest.distance, nearest.half, nearest.rise, nearest.out });
    };
    each(place, 0.0f, [&](int item) // Those of a line come one after another, and junctions last
    {
        if (item >= pieces)
        {
            if (auto hit = hitOn(m_junctions[item - pieces], place))
            {
                hit->owner = static_cast<int>(m_lines.size()) + item - pieces;
                visit(*hit);
            }
            return;
        }
        const Piece& piece = m_pieces[item];
        const Node*  node  = &m_lines[piece.line].nodes[piece.node];
        const Spot   spot  = spotOn(node[0], node[1], place);
        if (piece.line == line && node->along - along < LOOP)
        {
            if (spot.distance < nearest.distance) nearest = spot, along = node->along;
            return;
        }
        finish();
        nearest = spot, line = piece.line, along = node->along;
    });
    finish();
}

std::optional<Bridge::Deck> RoadRibbons::topAt(glm::vec2 place, float below) const
{
    std::optional<Bridge::Deck> best;
    eachAt(place, [&](const Hit& hit)
    {
        const float shoulder = shoulderOf(hit.half), past = std::max(shoulder - hit.inside, 0.0f) / shoulder;
        const float in = std::sqrt(std::max(1.0f - past * past, 0.02f)), height = hit.height - DROP * (1.0f - in);
        if (height > below || (best && best->height >= height)) return;
        best = { height, normalOf(hit.rise - hit.out * (DROP / shoulder * past / in)) };
    });
    return best;
}

float RoadRibbons::undersideAbove(glm::vec2 place, float above) const
{
    float lowest = std::numeric_limits<float>::max();
    eachAt(place, [&](const Hit& hit)
    {
        if (hit.height > above) lowest = std::min(lowest, hit.height - thicknessOf(hit.half));
    });
    return lowest;
}

float RoadRibbons::toEdge(glm::vec2 place, float most) const
{
    float nearest = most;
    each(place, most, [&](int item)
    {
        if (item < static_cast<int>(m_pieces.size()))
        {
            const Node* node = &m_lines[m_pieces[item].line].nodes[m_pieces[item].node];
            const Spot  spot = spotOn(node[0], node[1], place);
            nearest = std::min(nearest, spot.distance - spot.half);
            return;
        }
        const Junction& junction = m_junctions[item - m_pieces.size()];
        Rim rim{};
        const float distance = toOutline(junction, place, rim);
        nearest = std::min(nearest, hitOn(junction, place) ? -distance : distance);
    });
    return nearest;
}

bool RoadRibbons::isCovered(const glm::vec3& place, int owner, float inside) const
{
    bool covered = false;
    eachAt(flat(place), [&](const Hit& hit) { covered = covered || (hit.owner != owner && hit.inside > inside && std::abs(hit.height - place.y) < SAME); });
    return covered;
}

bool RoadRibbons::isBelow(const glm::vec3& place, float around) const
{
    bool below = false;
    each(flat(place), around, [&](int item)
    {
        if (below) return;
        if (item < static_cast<int>(m_pieces.size()))
        {
            const Node* node = &m_lines[m_pieces[item].line].nodes[m_pieces[item].node];
            const Spot  spot = spotOn(node[0], node[1], flat(place));
            below = spot.distance < spot.half + around && spot.height < place.y - SAME;
            return;
        }
        const Junction& junction = m_junctions[item - m_pieces.size()];
        Rim rim{};
        below = (hitOn(junction, flat(place)) || toOutline(junction, flat(place), rim) < around) && fieldAt(junction, flat(place)).height < place.y - SAME;
    });
    return below;
}

// What is drawn

std::vector<glm::ivec2> RoadRibbons::chunks() const
{
    std::map<std::pair<int, int>, bool> found;
    const auto add = [&](const glm::vec3& at) { found[{ static_cast<int>(std::floor(at.x / CHUNK)), static_cast<int>(std::floor(at.z / CHUNK)) }] = true; };
    for (const Stretch& line : m_lines)
        for (const Node& node : line.nodes) add(node.at);
    for (const Junction& junction : m_junctions) add(junction.at);
    std::vector<glm::ivec2> chunks;
    for (const auto& [chunk, _] : found) chunks.emplace_back(chunk.first, chunk.second);
    return chunks;
}

RoadRibbons::Part RoadRibbons::build(glm::ivec2 chunk, const Height& ground) const
{
    Part part;
    Mesh& mesh = part.mesh;
    mesh.origin  = { (static_cast<float>(chunk.x) + 0.5f) * CHUNK, 0.0f, (static_cast<float>(chunk.y) + 0.5f) * CHUNK };
    mesh.origin.y = ground(mesh.origin.x, mesh.origin.z);
    mesh.lowest  = glm::vec3(std::numeric_limits<float>::max());
    mesh.highest = glm::vec3(std::numeric_limits<float>::lowest());
    Builder builder(mesh);

    // From where the top is flat, over the edge, and to the middle of the belly. Or only into the ground
    const auto outline = [](float half, bool hangs)
    {
        std::vector<Profile> rims;
        const float shoulder = shoulderOf(half);
        for (int i = 0; i <= ROUND; ++i)
        {
            const float angle = glm::half_pi<float>() * static_cast<float>(i) / ROUND;
            rims.push_back({ { half - shoulder * (1.0f - std::sin(angle)), -DROP * (1.0f - std::cos(angle)) },
                             glm::normalize(glm::vec2(std::sin(angle) / shoulder, std::cos(angle) / DROP)) });
        }
        const float belly = thicknessOf(half) - DROP;
        for (int i = 1; i <= ROUND; ++i)
        {
            const float angle = glm::half_pi<float>() * static_cast<float>(i) / ROUND;
            if (hangs) rims.push_back({ { half * std::cos(angle), -DROP - belly * std::sin(angle) }, glm::normalize(glm::vec2(std::cos(angle) / half, -std::sin(angle) / belly)) });
            else if (i == 1) rims.push_back({ { half - 0.1f, -DROP - UNDERGROUND }, { 1.0f, 0.0f } });
        }
        return rims;
    };
    const auto isHere = [&](const glm::vec3& at) { return glm::ivec2(glm::floor(flat(at) / CHUNK)) == chunk; };
    // The land further away may not have loaded
    constexpr float KNOWN = 40.0f;
    const glm::vec2 low = glm::vec2(chunk) * CHUNK - KNOWN, high = low + CHUNK + 2.0f * KNOWN;
    const auto dropAt = [&](const glm::vec3& at)
    {
        return at.x > low.x && at.z > low.y && at.x < high.x && at.z < high.y ? at.y - ground(at.x, at.z) : 0.0f;
    };
    const auto hangsAt = [&](const glm::vec3& at, float half)
    {
        float most = dropAt(at);
        for (const glm::vec2 off : { glm::vec2(half, 0), glm::vec2(-half, 0), glm::vec2(0, half), glm::vec2(0, -half) }) most = std::max(most, dropAt(at + upright(off)));
        return most > DROP + 0.1f;
    };

    const auto wall = [&](const glm::vec3& from, const glm::vec3& to, float left, float right, float bottom, float top)
    {
        constexpr float OVER = 0.05f; // So that no gaps open in a bend
        const glm::vec2 way = flat(to) - flat(from);
        const float length = glm::length(way);
        if (length < 0.01f) return;
        part.solids.push_back({ { .outline = { { -OVER, left }, { length + OVER, left }, { length + OVER, right }, { -OVER, right } }, .bottom = bottom, .top = top, .hull = {} },
                                ModelInstance::make(from, glm::angleAxis(std::atan2(-way.y, way.x), glm::vec3(0, 1, 0)), 1.0f, 1.0f, (to.y - from.y) / length) });
    };

    // A railing along places on the top, wherever it is far enough above the ground beside them. Where it goes on
    // beyond the first or last of them, someone else builds the rest
    struct Foot {
        glm::vec3 at;
        float     drop;
        bool      goesOn; ///< At an end: whether another begins there.
    };
    const auto railing = [&](const std::vector<Foot>& feet, int owner)
    {
        const int count = static_cast<int>(feet.size()) - 1;
        if (count < 1) return;
        std::vector<float> along(feet.size(), 0.0f);
        for (int i = 0; i < count; ++i) along[i + 1] = along[i] + glm::distance(flat(feet[i].at), flat(feet[i + 1].at));
        std::vector<char> railed(count), blocked(count);
        for (int i = 0; i < count; ++i)
        {
            railed[i] = std::max(feet[i].drop, feet[i + 1].drop) > RAILED;
            for (const float share : { 0.1f, 0.3f, 0.5f, 0.7f, 0.9f }) blocked[i] = blocked[i] || isCovered(glm::mix(feet[i].at, feet[i + 1].at, share), owner, 0.0f);
            railed[i] = railed[i] && !blocked[i];
        }
        const bool before = feet.front().goesOn && feet.front().drop > RAILED, after = feet.back().goesOn && feet.back().drop > RAILED;
        // Without short gaps, and then without short pieces
        for (const bool fills : { true, false })
            for (int from = 0; from < count;)
            {
                int to = from;
                bool isFree = true;
                while (to < count && static_cast<bool>(railed[to]) != fills) isFree = isFree && !blocked[to], ++to;
                const bool inner = (from > 0 || before) && (to < count || after), joined = (from == 0 && before) || (to == count && after);
                if (to > from && (fills ? inner && isFree && along[to] - along[from] < SHORTEST_GAP : !joined && along[to] - along[from] < SHORTEST_RAIL))
                    std::fill(railed.begin() + from, railed.begin() + to, fills);
                from = to + 1;
            }

        const glm::vec3 up(0, RAIL_HEIGHT, 0);
        const auto wayAt = [&](int i) { return glm::normalize(feet[std::min(i + 1, count)].at - feet[std::max(i - 1, 0)].at); };
        const auto end = [&](int i, float forward) // It bends down to the ground
        {
            glm::vec3 way = wayAt(i) * forward, at = feet[i].at + up, before = way;
            for (int step = 1; step <= 5; ++step)
            {
                const float angle = glm::half_pi<float>() * static_cast<float>(std::min(step, 4)) / 4.0f;
                const glm::vec3 next = step > 4 ? at - glm::vec3(0, RAIL_HEIGHT + 0.4f - RAIL_BEND, 0)
                                                : feet[i].at + up + way * (RAIL_BEND * std::sin(angle)) - glm::vec3(0, RAIL_BEND * (1.0f - std::cos(angle)), 0);
                // Almost upright keeps its sides where they are
                const glm::vec3 turned = glm::normalize(way * std::max(std::cos(angle), 0.01f) - glm::vec3(0, std::sin(angle), 0));
                builder.tube(at, next, before, turned, RAIL_RADIUS, RAIL_RADIUS, 10, Rail);
                at = next, before = turned;
            }
        };
        for (int i = 0; i < count; ++i)
        {
            if (!railed[i] || !isHere(feet[i].at)) continue;
            const glm::vec3 a = feet[i].at, b = feet[i + 1].at;
            builder.tube(a + up, b + up, wayAt(i), wayAt(i + 1), RAIL_RADIUS, RAIL_RADIUS, 10, Rail);
            if (i == 0 ? !before : !railed[i - 1]) end(i, -1.0f);
            if (i + 1 == count ? !after : !railed[i + 1]) end(i + 1, 1.0f);
            for (int post = static_cast<int>(std::ceil(along[i] / POSTS)); static_cast<float>(post) * POSTS < along[i + 1]; ++post)
            {
                const glm::vec3 foot = glm::mix(a, b, (static_cast<float>(post) * POSTS - along[i]) / (along[i + 1] - along[i]));
                builder.bar(foot - glm::vec3(0, 0.3f, 0), foot + up, POST_RADIUS, POST_RADIUS, 8, Post);
            }
            wall(a, b, -RAIL_RADIUS, RAIL_RADIUS, -0.4f, RAIL_HEIGHT + RAIL_RADIUS);
        }
    };

    const auto leg = [&](const glm::vec3& top, float half) // Unless it would stand on another road
    {
        const float radius = glm::clamp(half * 0.2f, 0.4f, 1.0f), foot = ground(top.x, top.z), head = top.y - thicknessOf(half) + 0.2f;
        if (head - foot <= LEGGED || isBelow(top, radius + 1.0f)) return;
        const float flare = std::min(2.0f, (head - foot) * 0.5f); // Wider towards the top
        builder.bar({ top.x, foot - UNDERGROUND, top.z }, { top.x, head - flare, top.z }, radius * 1.15f, radius, 12, Edge);
        builder.bar({ top.x, head - flare, top.z }, { top.x, head, top.z }, radius, radius * 1.7f, 12, Edge);
        ModelCollider shape{ .outline = {}, .bottom = foot - UNDERGROUND - head, .top = 0.0f, .hull = {} };
        for (int k = 0; k < 8; ++k)
        {
            const float angle = glm::two_pi<float>() * static_cast<float>(k) / 8.0f;
            shape.outline.push_back(glm::vec2(std::cos(angle), std::sin(angle)) * (radius * 1.1f));
        }
        part.solids.push_back({ std::move(shape), ModelInstance::make({ top.x, head, top.z }, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f) });
    };
    // What fills it, for whatever comes from below or from the side. Its top stays below that of the ribbon, so that nothing on it touches it
    const auto core = [&](const Node& a, const Node& b, const auto& topOver)
    {
        const float half = std::min(a.half, b.half), inner = half - shoulderOf(half);
        float lowest = 0.0f; // From the line between the two to the top, wherever that is lowest
        for (const float along : { 0.0f, 0.5f, 1.0f })
            for (const float side : { -1.0f, -0.5f, 0.0f, 0.5f, 1.0f })
            {
                const glm::vec3 middle = glm::mix(a.at, b.at, along);
                lowest = std::min(lowest, topOver(flat(middle) + rightOf(unit(flat(b.at) - flat(a.at))) * (side * inner)) - middle.y);
            }
        wall(a.at, b.at, -inner, inner, lowest - thicknessOf(half), lowest - DROP);
    };

    for (int number = 0; number < static_cast<int>(m_lines.size()); ++number)
    {
        const Stretch& line  = m_lines[number];
        const Course& nodes = line.nodes;
        if (std::ranges::none_of(nodes, [&](const Node& node) { return isHere(node.at); })) continue;
        const Surface top   = line.paved ? Road : Path;
        const int     count = static_cast<int>(nodes.size()) - 1;
        std::vector<char> hangs;
        for (const Node& node : nodes) hangs.push_back(hangsAt(node.at, node.half));

        for (const float side : { -1.0f, 1.0f })
        {
            std::vector<Foot> feet;
            for (const Node& node : nodes) feet.push_back({ node.beside(side * (node.half - RAIL_INSIDE)), dropAt(node.beside(side * (node.half + 2.5f))), false });
            feet.front().goesOn = line.meets[0], feet.back().goesOn = line.meets[1];
            railing(feet, number);
        }

        const auto put  = [](const Node& node, float side, const Profile& rim) { return node.beside(side * rim.at.x) + glm::vec3(0, rim.at.y, 0); };
        const auto upOf = [](const Node& node) { return normalOf(node.way * node.slope + node.right() * node.bank); };
        const auto turn = [&](const Node& node, float side, const Profile& rim) { return glm::normalize(upright(node.right() * (side * rim.normal.x)) + upOf(node) * rim.normal.y); };
        for (int i = 0; i < count; ++i)
        {
            const Node& a = nodes[i], &b = nodes[i + 1];
            const float length = b.along - a.along;
            if (!isHere(a.at) || length < 0.01f) continue;
            const bool hanging = hangs[i] || hangs[i + 1];
            const std::vector<Profile> from = outline(a.half, hanging), to = outline(b.half, hanging);
            const glm::vec3 up = upOf(a), endUp = upOf(b);
            for (const float side : { -1.0f, 1.0f })
            {
                builder.quad({ a.at, put(a, side, from[0]), put(b, side, to[0]), b.at }, { up, up, endUp, endUp }, top);
                for (std::size_t r = 0; r + 1 < from.size(); ++r)
                    builder.quad({ put(a, side, from[r]), put(b, side, to[r]), put(b, side, to[r + 1]), put(a, side, from[r + 1]) },
                                 { turn(a, side, from[r]), turn(b, side, to[r]), turn(b, side, to[r + 1]), turn(a, side, from[r + 1]) }, Edge);
            }

            for (const bool last : { false, true })
                if (line.meets[last] && i == (last ? count - 1 : 0))
                    builder.tuck(put(last ? b : a, -1, (last ? to : from)[0]), put(last ? b : a, 1, (last ? to : from)[0]), last ? endUp : up, last ? endUp : up,
                                 (last ? b : a).way * (last ? 1.0f : -1.0f), top);

            // Lines, unless another road lies there
            const auto stripe = [&](float begin, float end, float offset, float endOffset)
            {
                const auto corner = [&](float share, float side)
                {
                    return glm::mix(a.beside(offset + DASH_HALF * side), b.beside(endOffset + DASH_HALF * side), share) + up * DASH_ABOVE;
                };
                if (!isCovered(glm::mix(a.beside(offset), b.beside(endOffset), (begin + end) / 2.0f), number, 0.0f))
                    builder.quad({ corner(begin, -1), corner(begin, 1), corner(end, 1), corner(end, -1) }, { up, up, endUp, endUp }, Line);
            };
            const auto dashes = [&](float offset, float endOffset)
            {
                for (int dash = static_cast<int>(std::floor(a.along / DASHES)); static_cast<float>(dash) * DASHES < b.along; ++dash)
                {
                    const float begin = std::max(static_cast<float>(dash) * DASHES - a.along, 0.0f) / length;
                    const float end   = std::min(static_cast<float>(dash) * DASHES + DASH - a.along, length) / length;
                    if (end > begin) stripe(begin, end, offset, endOffset);
                }
            };
            const float half = std::min(a.half, b.half);
            if (line.paved && half >= BROAD)
                for (const float side : { -1.0f, 1.0f }) stripe(0.0f, 1.0f, side * 0.35f, side * 0.35f), dashes(side * a.half * 0.48f, side * b.half * 0.48f);
            else if (line.paved && half >= LINED) dashes(0.0f, 0.0f);

            if (hanging) core(a, b, [&](glm::vec2 place) { return spotOn(a, b, place).height; });
            const int   which = static_cast<int>(std::ceil(a.along / LEGS - 0.5f));
            const float at    = ((static_cast<float>(which) + 0.5f) * LEGS - a.along) / length;
            if (at >= 0.0f && at < 1.0f)
            {
                const Node middle = nodeAt(nodes, glm::mix(a.along, b.along, at));
                if (half > 5.0f) leg(middle.beside(-half * 0.5f), half), leg(middle.beside(half * 0.5f), half);
                else leg(middle.at, half);
            }
        }

        for (const bool last : { false, true })
        {
            if (line.meets[last]) continue;
            const Node& end = last ? nodes.back() : nodes.front();
            if (!isHere(end.at) || isCovered(end.at, number, end.half)) continue;
            // Half a circle
            const std::vector<Profile> rims = outline(end.half, hangs[last ? count : 0]);
            const glm::vec2 rise = end.way * end.slope + end.right() * end.bank;
            const glm::vec3 up   = normalOf(rise);
            constexpr int SIDES = 20;
            const auto out = [&](int side)
            {
                const float angle = glm::pi<float>() * static_cast<float>(side) / SIDES;
                return end.right() * std::cos(angle) + end.way * (std::sin(angle) * (last ? 1.0f : -1.0f));
            };
            const auto place = [&](glm::vec2 way, const Profile& rim) { return end.at + upright(way * rim.at.x, rim.at.y + glm::dot(way, rise) * rim.at.x); };
            const auto turned = [&](glm::vec2 way, const Profile& rim) { return glm::normalize(upright(way * rim.normal.x) + up * rim.normal.y); };
            for (int i = 0; i < SIDES; ++i)
            {
                const glm::vec2 a = out(i), b = out(i + 1);
                builder.quad({ end.at, place(a, rims[0]), place(b, rims[0]), end.at }, { up, up, up, up }, top);
                for (std::size_t r = 0; r + 1 < rims.size(); ++r)
                    builder.quad({ place(a, rims[r]), place(b, rims[r]), place(b, rims[r + 1]), place(a, rims[r + 1]) },
                                 { turned(a, rims[r]), turned(b, rims[r]), turned(b, rims[r + 1]), turned(a, rims[r + 1]) }, Edge);
            }
        }
    }

    for (std::size_t number = 0; number < m_junctions.size(); ++number)
    {
        const Junction& junction = m_junctions[number];
        if (!isHere(junction.at)) continue;
        const Surface top   = junction.paved ? Road : Path;
        const int     owner = static_cast<int>(m_lines.size() + number);
        const auto on = [&](glm::vec2 place) { return upright(place, fieldAt(junction, place).height); };
        bool  hanging = false;
        float widest = 0.0f;
        for (const auto& corner : junction.corners)
            for (const Rim& rim : corner) hanging = hanging || dropAt(on(rim.at)) > DROP + 0.1f, widest = std::max(widest, rim.half);

        struct Vertex {
            glm::vec3 at, normal;
        };
        for (const auto& corner : junction.corners)
        {
            float broad = 0.0f;
            for (const Rim& rim : corner) broad = std::max(broad, glm::distance(rim.at, rim.middle));
            const int rows = std::max(2, static_cast<int>(std::ceil(broad / FINE)));
            std::vector<std::vector<Vertex>> strips;
            std::vector<Foot> feet;
            for (const Rim& rim : corner)
            {
                std::vector<Vertex>& strip = strips.emplace_back();
                const std::vector<Profile> profile = outline(rim.half, hanging);
                const auto add = [&](glm::vec2 place, float down, glm::vec2 normal)
                {
                    const Hit hit = fieldAt(junction, place);
                    strip.push_back({ upright(place, hit.height + down), glm::normalize(upright(rim.out * normal.x) + normalOf(hit.rise) * normal.y) });
                };
                const glm::vec2 inner = rim.at - rim.out * shoulderOf(rim.half);
                for (int row = 0; row < rows; ++row) add(glm::mix(rim.middle, inner, static_cast<float>(row) / static_cast<float>(rows)), 0.0f, { 0.0f, 1.0f });
                for (std::size_t r = 0; r < profile.size(); ++r)
                    // The belly goes to the middle of the road, however far away that is
                    add(r <= ROUND || !hanging ? rim.at - rim.out * (rim.half - profile[r].at.x) : glm::mix(rim.middle, rim.at, profile[r].at.x / rim.half),
                        profile[r].at.y, profile[r].normal);
                feet.push_back({ on(rim.at - rim.out * RAIL_INSIDE), dropAt(on(rim.at + rim.out * 2.5f)), false });
            }
            for (std::size_t i = 0; i + 1 < strips.size(); ++i)
                for (std::size_t r = 0; r + 1 < strips[i].size(); ++r)
                {
                    const Vertex &a = strips[i][r], &b = strips[i + 1][r], &c = strips[i + 1][r + 1], &d = strips[i][r + 1];
                    builder.quad({ a.at, b.at, c.at, d.at }, { a.normal, b.normal, c.normal, d.normal }, static_cast<int>(r) < rows ? top : Edge);
                }
            // Where it joins the next corner, and the roads
            for (std::size_t i = 0; i + 1 < strips.size(); ++i)
                if (glm::distance(corner[i].middle, corner[i + 1].middle) > 1.0e-3f)
                {
                    const glm::vec2 way = unit(corner[i + 1].middle - corner[i].middle), side = rightOf(way), in = (corner[i].at + corner[i + 1].at - corner[i].middle - corner[i + 1].middle);
                    builder.tuck(strips[i][0].at, strips[i + 1][0].at, strips[i][0].normal, strips[i + 1][0].normal, glm::dot(side, in) > 0.0f ? -side : side, top);
                }
            for (const bool last : { false, true })
            {
                const std::vector<Vertex>& strip = last ? strips.back() : strips.front();
                const Rim& rim = last ? corner.back() : corner.front(), &inner = last ? corner[corner.size() - 2] : corner[1];
                glm::vec2 out = unit(rightOf(rim.out));
                if (glm::dot(out, rim.middle - inner.middle) < 0.0f) out = -out;
                for (int r = 0; r < rows; ++r) builder.tuck(strip[r].at, strip[r + 1].at, strip[r].normal, strip[r + 1].normal, out, top);
            }
            feet.front().goesOn = feet.back().goesOn = true;
            railing(feet, owner);
        }
        if (!hanging) continue;
        for (std::size_t i = 0; i < junction.arms.size(); ++i)
        {
            const Course& arm = junction.arms[i];
            for (std::size_t k = 0; k + 1 < arm.size() && arm[k].along < junction.cuts[i]; ++k)
                core(arm[k], arm[k + 1].along < junction.cuts[i] ? arm[k + 1] : nodeAt(arm, junction.cuts[i]),
                     [&](glm::vec2 place) { return fieldAt(junction, place).height; });
        }
        leg(junction.at, widest);
    }
    return part;
}

std::vector<RibbonLine> readRibbons(const std::string& json)
{
    constexpr float FURTHEST = 200000.0f, WIDEST = 50.0f; // Metres. Beyond that it is no road
    std::vector<RibbonLine> lines;
    if (json.empty()) return lines;
    try
    {
        const auto data = nlohmann::json::parse(json);
        for (const auto& entry : data.value("ribbons", nlohmann::json::array()))
        {
            RibbonLine line{ .paved = entry.value("paved", true), .points = {} };
            bool isSound = true;
            for (const auto& p : entry.at("points"))
            {
                line.points.push_back({ { p.at(0).get<float>(), p.at(1).get<float>(), p.at(2).get<float>() }, p.at(3).get<float>(),
                                        p.size() > 4 ? p.at(4).get<float>() : 0.0f });
                const auto& [place, half, rise] = line.points.back();
                isSound &= std::abs(place.x) < FURTHEST && std::abs(place.y) < FURTHEST && std::abs(place.z) < FURTHEST && half > 0.0f && half < WIDEST && std::abs(rise) < 10.0f;
            }
            if (isSound) lines.push_back(std::move(line));
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "Ribbons: " << e.what() << std::endl;
    }
    return lines;
}
