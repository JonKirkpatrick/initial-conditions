/**
 * @file RoadRibbon.h
 * @brief Roads as thick, soft ribbons: on the ground, through the air and where they meet, all of one shape.
 */

#pragma once
#include "environment/Bridge.h"
#include "renderer/Model.h"

#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

/// Where one goes, as the region lists it. Those that end in the same place meet there.
struct RibbonLine {
    struct Point {
        glm::vec3 at;   ///< World position of the middle of its top.
        float     half;        ///< Half its width, in metres.
        float     bank = 0.0f; ///< Metres it rises per metre to its right. All that meet must lie in one plane there.
    };
    bool               paved = true;
    std::vector<Point> points;
};

/**
 * @brief All the ribbons of a map.
 *
 * Its edges are round and go on into the ground, which hides where the two do not quite fit. Where the ground
 * falls away it gets a belly, legs and railings, so there is no difference between a road and a bridge.
 *
 * Its top has a slope everywhere, and that never jumps. Where several meet, each ends at a cut across it, and the
 * junction between the cuts is a surface of its own: the heights of all of them, blended, with an outline that leaves
 * the edge of one and comes into that of the next along a Bezier curve.
 */
class RoadRibbons {
public:
    static constexpr float ABOVE    = 0.35f; ///< Metres from the ground a line was made for to the top of its ribbon.
    static constexpr float SHOULDER = 1.2f;  ///< Metres of the edge that are round, or less on a narrow one.
    static constexpr float DROP     = 0.9f;  ///< Metres from its top to its widest part.
    static constexpr float CHUNK    = 512.0f; ///< Metres along each side of what is built at once.

    /// What a face is made of.
    enum Surface : std::uint32_t { Road, Path, Edge, Line, Rail, Post, SURFACES };

    using Height = std::function<float(float x, float z)>;

    struct Mesh {
        glm::vec3                  origin; ///< World position that the vertices are given from.
        std::vector<ModelVertex>   vertices; ///< With a Surface for their material.
        std::vector<std::uint32_t> indices;
        glm::vec3                  lowest, highest; ///< World corners of a box around it.
    };

    /// Something that blocks movement.
    struct Solid {
        ModelCollider shape;
        ModelInstance place;
    };

    struct Part {
        Mesh               mesh;
        std::vector<Solid> solids;
    };

    explicit RoadRibbons(std::vector<RibbonLine> lines = {});

    bool empty() const { return m_lines.empty(); }

    /// The highest top at a world X and Z that is not above `below`.
    std::optional<Bridge::Deck> topAt(glm::vec2 place, float below) const;

    /// The lowest underside there of one whose top is above `above`, or far up.
    float undersideAbove(glm::vec2 place, float above) const;

    /// Metres to the edge of the nearest one seen from above, negative on it. Tells no more than `most`.
    float toEdge(glm::vec2 place, float most) const;

    /// The chunks that have any.
    std::vector<glm::ivec2> chunks() const;

    /// What there is to draw and to run into in one of them.
    Part build(glm::ivec2 chunk, const Height& ground) const;

    /// How many junctions there are, and at how many the roads never get clear of each other, so that their edges meet unevenly.
    int junctions() const { return static_cast<int>(m_junctions.size()); }
    int crowded() const { return m_crowded; }

private:
    struct Node { ///< A cross-section.
        glm::vec3 at;
        glm::vec2 way;   ///< Unit direction it goes in.
        float     half, slope, bank;
        float     along; ///< Metres from the start.

        glm::vec2 right() const { return { -way.y, way.x }; }
        glm::vec3 beside(float side) const { return { at.x + right().x * side, at.y + bank * side, at.z + right().y * side }; }
    };
    using Course = std::vector<Node>;

    struct Spot { ///< Of a place, seen from a course.
        float     distance, half, height;
        glm::vec2 rise;  ///< Metres the top climbs per metre of X and Z.
        glm::vec2 out;   ///< Unit direction from the middle to the place.
    };
    struct Hit { ///< A top at a place.
        int       owner; ///< Of a line, or of a junction plus the number of lines.
        float     height, inside, half; ///< `inside` is metres from the edge.
        glm::vec2 rise, out;
    };
    struct Stretch { ///< A road between two junctions.
        bool   paved;
        Course nodes;             ///< From cut to cut.
        bool   meets[2]{};        ///< Whether a junction lies at either end.
    };
    struct Rim { ///< A place on the outline of a junction.
        glm::vec2 at, out, middle; ///< `middle` is the place on the middle of a road that goes with it.
        float     half;
    };
    struct Junction {
        glm::vec3                     at;
        bool                          paved = false, isCrowded = false;
        float                         gap;     ///< Metres between two roads where they count as clear of each other.
        std::vector<Course>           arms;    ///< The roads, seen from the junction, a little further than their cuts.
        std::vector<float>            cuts;    ///< Metres along each.
        std::vector<std::vector<Rim>> corners; ///< From the right edge of each arm to the left edge of the next.
        glm::vec2                     low, high;
    };

    static Course refine(const std::vector<RibbonLine::Point>& points);
    static Node   nodeAt(const Course& course, float along);
    static Course reversed(const Course& course);
    static Spot   spotOn(const Node& a, const Node& b, glm::vec2 place);
    static Spot   spotOn(const Course& course, glm::vec2 place);

    void  meet();
    static bool cut(Junction& junction, const std::vector<float>& room); ///< Whether all of its roads get clear of each other.
    static std::vector<Rim> corner(const Junction& junction, std::size_t arm);
    static Hit    fieldAt(const Junction& junction, glm::vec2 place); ///< Without its edges.
    static std::optional<Hit> hitOn(const Junction& junction, glm::vec2 place);
    static float  toOutline(const Junction& junction, glm::vec2 place, Rim& nearest);
    template <typename Visit> void each(glm::vec2 place, float around, Visit&& visit) const;
    /// The ribbons at a place, each once.
    template <typename Visit> void eachAt(glm::vec2 place, Visit&& visit) const;
    bool  isCovered(const glm::vec3& place, int owner, float inside) const; ///< By another ribbon at about that height.
    bool  isBelow(const glm::vec3& place, float around) const;              ///< Whether a ribbon passes below.
    static float shoulderOf(float half) { return glm::min(SHOULDER, half * 0.45f); }
    static float thicknessOf(float half) { return DROP + glm::clamp(half * 0.3f, 0.4f, 1.3f); }

    struct Piece { ///< From one node to the next.
        int line, node;
    };
    std::vector<Stretch>        m_lines;
    std::vector<Junction>      m_junctions;
    int                        m_crowded = 0;
    std::vector<Piece>         m_pieces; ///< Of all lines, in order.
    glm::vec2                  m_corner{ 0.0f };
    glm::ivec2                 m_cells{ 0 };
    std::vector<int>           m_starts; ///< Of every cell in m_inCell, and one more.
    std::vector<int>           m_inCell; ///< Pieces, and junctions after the last of them, cell by cell.
};

/// The ribbons in the JSON of a terrain manifest, see TerrainManifest::ribbons(). Empty if there are none.
std::vector<RibbonLine> readRibbons(const std::string& json);
