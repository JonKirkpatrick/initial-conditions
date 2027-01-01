#include "renderer/MapRoads.h"
#include "core/Assets.h"
#include "environment/RoadRibbon.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/type_ptr.hpp>

namespace {

// Pixels on a screen 1080 high
constexpr float BORDER = 0.9f;                                  // Around a road
constexpr std::array<float, 4> LEAST{ 0.7f, 1.3f, 1.8f, 2.3f }; // Half the width of a road, by its kind
constexpr float CLOSE = 7.0f, THINNEST = 0.3f;                  // Metres per pixel from which on they get thinner, and their least share

struct RoadVertex
{
    glm::vec2 place, aside;
    float     half;
};

glm::vec2 flat(const glm::vec3& v) { return { v.x, v.z }; }

/// Without the points that hardly change the line between their neighbours.
std::vector<RibbonLine::Point> simpler(const std::vector<RibbonLine::Point>& points)
{
    constexpr float OFF = 0.6f; // Metres
    std::vector<RibbonLine::Point> kept{ points.front() };
    for (std::size_t from = 0, to = 2; to < points.size(); ++to)
    {
        const glm::vec2 a = flat(points[from].at), way = flat(points[to].at) - a;
        const float     length = std::max(glm::length(way), 1.0e-3f);
        const bool isStraight = std::all_of(points.begin() + from + 1, points.begin() + to, [&](const RibbonLine::Point& p)
        {
            const glm::vec2 off = flat(p.at) - a;
            return std::abs(off.x * way.y - off.y * way.x) / length < OFF;
        });
        if (isStraight) continue;
        from = to - 1;
        kept.push_back(points[from]);
    }
    kept.push_back(points.back());
    return kept;
}

} // namespace

MapRoads::MapRoads()
    : m_program(Assets::Instance().getGLProgram("MiniMapRoad"))
{
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    const auto attribute = [](GLuint location, GLint count, std::size_t offset)
    {
        glEnableVertexAttribArray(location);
        glVertexAttribPointer(location, count, GL_FLOAT, GL_FALSE, sizeof(RoadVertex), reinterpret_cast<const void*>(offset));
    };
    attribute(0, 2, offsetof(RoadVertex, place));
    attribute(1, 2, offsetof(RoadVertex, aside));
    attribute(2, 1, offsetof(RoadVertex, half));
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

MapRoads::~MapRoads()
{
    glDeleteVertexArrays(1, &m_vao);
    glDeleteBuffers(1, &m_vbo);
}

void MapRoads::set(const std::vector<RibbonLine>& roads)
{
    // Half their width, in metres. Landfall gives every kind of road one width: see WIDTHS and DIVIDED in its network.py
    constexpr float STREET = 3.2f, MAIN = 5.4f, HIGHWAY = 5.9f;
    constexpr int   ROUND  = 8; // Corners of the disc at each end, which fills the gaps where roads meet

    std::vector<RoadVertex> vertices;
    for (std::vector<Piece>& pieces : m_roads) pieces.clear();
    for (const RibbonLine& road : roads)
    {
        if (road.points.size() < 2) continue;
        const auto  points = simpler(road.points);
        const float half   = road.points[road.points.size() / 2].half;
        const Kind  kind   = !road.paved || half < STREET ? Path : half < MAIN ? Street : half < HIGHWAY ? Main : Highway;

        const auto first = static_cast<GLint>(vertices.size());
        std::vector<std::pair<RoadVertex, RoadVertex>> sides;
        for (std::size_t i = 0; i < points.size(); ++i)
        {
            const auto way = [&](std::size_t from, std::size_t to)
            {
                const glm::vec2 along = flat(points[to].at) - flat(points[from].at);
                return along / std::max(glm::length(along), 1.0e-3f);
            };
            const glm::vec2 before = way(i == 0 ? 0 : i - 1, i == 0 ? 1 : i), after = i + 1 == points.size() ? before : way(i, i + 1);
            const glm::vec2 sum = before + after, along = glm::length(sum) > 0.1f ? glm::normalize(sum) : after;
            const glm::vec2 aside = glm::vec2(-along.y, along.x) / std::max(glm::dot(along, after), 0.5f); // A little further out in a bend
            const glm::vec2 at = flat(points[i].at);
            sides.push_back({ { at, aside, points[i].half }, { at, -aside, points[i].half } });
        }
        for (std::size_t i = 0; i + 1 < sides.size(); ++i)
            for (const RoadVertex& v : { sides[i].first, sides[i].second, sides[i + 1].first, sides[i + 1].first, sides[i].second, sides[i + 1].second })
                vertices.push_back(v);
        for (const RibbonLine::Point& end : { points.front(), points.back() })
            for (int i = 0; i < ROUND; ++i)
            {
                const auto rim = [&](int corner)
                {
                    const float angle = glm::two_pi<float>() * static_cast<float>(corner) / static_cast<float>(ROUND);
                    return RoadVertex{ flat(end.at), { std::cos(angle), std::sin(angle) }, end.half };
                };
                vertices.push_back({ flat(end.at), { 0.0f, 0.0f }, end.half });
                vertices.push_back(rim(i));
                vertices.push_back(rim(i + 1));
            }

        glm::vec2 low = flat(points.front().at), high = low;
        for (const RibbonLine::Point& p : points) low = glm::min(low, flat(p.at)), high = glm::max(high, flat(p.at));
        m_roads[kind].push_back({ first, static_cast<GLsizei>(vertices.size()) - first, 0.5f * (low + high), 0.5f * glm::distance(low, high) + 2.0f * half });
    }
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(vertices.size() * sizeof(RoadVertex)), vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void MapRoads::draw(const Frame& frame, const MapColours& colours) const
{
    Uniforms::useProgram(m_program);
    glUniform2fv(Uniforms::MiniMap::Place, 1, glm::value_ptr(frame.place));
    glUniform2fv(Uniforms::MiniMap::Ahead, 1, glm::value_ptr(frame.ahead));
    glUniform2fv(Uniforms::MiniMap::Anchor, 1, glm::value_ptr(frame.anchor));
    glUniform2fv(Uniforms::MiniMap::Size, 1, glm::value_ptr(frame.size));
    glUniform1f(Uniforms::MiniMap::Scale, frame.scale);

    // From far away they would hide the land
    const float thin = std::clamp(CLOSE / (frame.scale * frame.pixel), THINNEST, 1.0f);
    const float seen = glm::length(glm::max(frame.anchor, frame.size - frame.anchor)) * frame.scale; // Metres to its furthest corner
    std::array<std::vector<GLint>, KINDS>   firsts;
    std::array<std::vector<GLsizei>, KINDS> counts;
    for (std::size_t kind = 0; kind < KINDS; ++kind)
        for (const Piece& piece : m_roads[kind])
            if (glm::distance(piece.centre, frame.place) < seen + piece.reach) firsts[kind].push_back(piece.first), counts[kind].push_back(piece.count);

    glBindVertexArray(m_vao);
    const auto draw = [&](std::size_t kind, float border, MapColours::Part colour)
    {
        if (firsts[kind].empty()) return;
        glUniform1f(Uniforms::MiniMap::Least, LEAST[kind] * frame.pixel * thin);
        glUniform1f(Uniforms::MiniMap::Border, border);
        glUniform4fv(Uniforms::MiniMap::Colour, 1, glm::value_ptr(colours.parts[colour]));
        glMultiDrawArrays(GL_TRIANGLES, firsts[kind].data(), counts[kind].data(), static_cast<GLsizei>(firsts[kind].size()));
    };
    // All borders first, so that none crosses a road. Paths have none
    draw(Path, 0.0f, MapColours::Path);
    for (const Kind kind : { Street, Main, Highway }) draw(kind, BORDER * frame.pixel * thin, MapColours::Border);
    draw(Street, 0.0f, MapColours::Street);
    draw(Main, 0.0f, MapColours::Main);
    draw(Highway, 0.0f, MapColours::Highway);
    glBindVertexArray(0);
    Uniforms::useProgram(0);
}
