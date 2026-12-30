/**
 * @file RoadBridge.h
 * @brief The bridges that carry the roads and paths of the map, as the terrain's manifest lists them.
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

/// Where one goes, as the manifest gives it.
struct RoadBridgeLine {
    std::string            name;
    float                  width = 0.0f; ///< Of the road, in metres.
    bool                   paved = true;
    std::vector<glm::vec3> points;       ///< World positions along the middle of the road.
};

/**
 * @brief One such bridge: it follows its points, has railings, and stands on columns where nothing is in their way.
 *
 * Where it ends above the ground and no other bridge goes on, a ramp leads down.
 */
class RoadBridge {
public:
    /// What the land is like. Heights in metres; toRoad as in Land.
    struct Surroundings {
        std::function<float(float x, float z)> height;
        std::function<float(float x, float z)> toRoad;
    };

    /// What a face of the mesh is made of.
    enum Surface : std::uint32_t { Asphalt, Concrete, Girder, Rail, Planks, DarkPlanks, Wood, SURFACES };

    struct Mesh {
        glm::vec3                  origin; ///< World position that the vertices are given from.
        std::vector<ModelVertex>   vertices; ///< With a Surface for their material.
        std::vector<std::uint32_t> indices;
    };

    /// Something that blocks movement.
    struct Solid {
        ModelCollider shape;
        ModelInstance place;
    };

    /// @param all Every bridge there is, since they join and cross. This one is at `index`.
    RoadBridge(const std::vector<RoadBridgeLine>& all, std::size_t index, const Surroundings& land);

    /// The deck above or below a world X and Z, if there is any.
    std::optional<Bridge::Deck> deckAt(glm::vec2 place) const;

    /// Height of the deck at the nearest place on it.
    float heightBeside(glm::vec2 place) const;

    /// Metres to the edge of the deck seen from above, negative on it. Tells no more than `most`.
    float toEdge(glm::vec2 place, float most) const;

    float thickness() const { return m_thickness; } ///< Metres from the top of the deck to its underside.
    float length() const { return m_nodes.back().along; }
    glm::vec3 lowest() const { return m_low; }   ///< Corner of a box around it.
    glm::vec3 highest() const { return m_high; } ///< And the opposite one.

    Mesh mesh() const;
    std::vector<Solid> solids() const;

private:
    struct Node {
        glm::vec3 at;
        glm::vec2 side{ 0.0f };   ///< To the right, a little longer in a bend.
        float     along  = 0.0f;  ///< Metres from the start.
        float     ground = 0.0f;  ///< Height of the land there: the lowest across the deck.
        bool      isRamp = false; ///< Leads down from an end.
    };
    struct Column {
        glm::vec2 at;
        float     radius, bottom, top;
    };
    struct Cap { ///< Beam across the tops of two columns.
        glm::vec3 middle;
        glm::vec2 way;
        float     halfLength;
    };
    struct Nearest {
        std::size_t segment;
        float       share;    ///< Of the way along the segment.
        float       distance; ///< Seen from above, in metres.
        bool        isPast;   ///< Beyond either end.
    };

    Nearest   nearestTo(glm::vec2 place) const;
    float     heightOf(const Nearest& nearest) const;
    void      addRamp(bool atEnd, const Surroundings& land);
    void      addColumns(const std::vector<RoadBridgeLine>& all, std::size_t index, const Surroundings& land);
    bool      isMassive(std::size_t segment) const; ///< Solid down to the ground.
    glm::vec2 wayOf(std::size_t segment) const;

    float               m_halfWidth;
    float               m_roadHalf; ///< Without what the railings stand on.
    float               m_thickness;
    bool                m_isWide;   ///< Carries cars.
    bool                m_paved;
    bool                m_grounded[2]{}; ///< Whether each end lies on land.
    std::vector<Node>   m_nodes;
    std::vector<bool>   m_rails; ///< Left and right of every segment.
    std::vector<Column> m_columns;
    std::vector<Cap>    m_caps;
    glm::vec3           m_low{ 0.0f }, m_high{ 0.0f };
    float               m_lift = 0.0f; ///< Millimetres that keep decks which overlap from flickering.
};

/**
 * @brief Loads the bridges that a terrain manifest lists.
 *
 * Entries that cannot be used are reported and skipped; the rest still load. A manifest need not have any.
 */
std::vector<RoadBridgeLine> loadRoadBridges(const std::string& manifest);
