/**
 * @file CollisionWorld.h
 * @brief Keeps the player out of props and orbs, and on top of boulders.
 */

#pragma once
#include <SFML/System/Vector2.hpp>
#include <array>
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <optional>
#include <unordered_map>
#include <vector>

struct ModelCollider;
struct ModelInstance;

/**
 * @brief Everything solid. Props stay put and are looked up through a grid; orbs move, so the
 *        few near the player are listed again every frame.
 */
class CollisionWorld {
public:
    /// An upright cylinder that things get in the way of.
    struct Body {
        float radius; ///< Metres.
        float feet;   ///< World height of the bottom.
        float head;   ///< World height of the top.
    };

    /// A sphere or ellipsoid that may move from frame to frame.
    struct Ellipsoid {
        glm::vec3 centre;   ///< World position.
        glm::mat3 semiAxes; ///< Columns point from the centre to the surface, at right angles to each other.
    };

    /// How much higher something may be for a body to step onto it, in metres.
    static constexpr float STEP_UP = 0.5f;

    /// Adds one collision shape of a placed prop. Returns a number to move it by.
    std::uint32_t addProp(const ModelCollider& shape, const ModelInstance& instance);

    /// Takes a prop's shape away. Its number may be given to another one later.
    void removeProp(std::uint32_t prop);

    /**
     * @brief Turns a prop's shape about the prop's origin, as when a gate swings.
     * @param instance Where the prop is now.
     * @param spin How fast it is turning, in radians per second counter-clockwise from above.
     */
    void moveProp(std::uint32_t prop, const ModelCollider& shape, const ModelInstance& instance, float spin);

    /// How far a body standing at a world X and Z overlaps one prop, in metres.
    float overlap(std::uint32_t prop, sf::Vector2f position, const Body& body) const;

    /// How far a sphere overlaps one prop, in metres.
    float overlap(std::uint32_t prop, const glm::vec3& centre, float radius) const;

    void clearMovers() { m_movers.clear(); }
    void addMover(const Ellipsoid& mover) { m_movers.push_back(mover); }

    /**
     * @brief Moves a body from one place towards another, sliding around whatever is in the way.
     * @param from World X and Z where the move starts.
     * @param to World X and Z where it would end with nothing in the way.
     * @param dt Seconds the move takes. If something has moved into the body, it is eased out
     *           at a limited speed rather than all at once.
     * @param[in,out] velocity Loses the part that pushes into an obstacle.
     * @return World X and Z where the body ends up.
     */
    sf::Vector2f slide(sf::Vector2f from, sf::Vector2f to, float dt, const Body& body, glm::vec3& velocity) const;

    /// Something to stand on.
    struct Top {
        float     height;
        glm::vec3 normal;
    };

    /**
     * @brief The top of the highest boulder at a world X and Z, for a body whose feet are at a height of `from`.
     *
     * One that is higher than a step does not count, as the body is beside or below it.
     */
    std::optional<Top> topAt(glm::vec2 place, float from) const;

    /// Which props to look at. Boulders have a true shape, and everything else is upright.
    enum class Props { All, Upright, Boulders };

    /**
     * @brief Reports every prop that a sphere touches.
     * @param touch Receives the direction out of the prop, the overlap in metres, and the speed at
     *              which the prop's surface moves in that direction.
     */
    void forEachPropContact(const glm::vec3& centre, float radius,
                            const std::function<void(const glm::vec3& normal, float depth, float speed)>& touch,
                            Props which = Props::All) const;

private:
    struct Shape {
        std::vector<glm::vec2> outline; ///< Convex, in world X and Z. A single point makes a circle.
        float margin = 0.0f;            ///< Distance the shape extends beyond its outline.
        float bottom = 0.0f;
        float top    = 0.0f;

        // Fences on a slope are higher at one end
        glm::vec2 slope{ 0.0f };      ///< Metres the bottom and top rise per metre in world X and Z.
        glm::vec2 anchor{ 0.0f };     ///< The prop's origin, where they are as given above.
        glm::vec2 riseLimits{ 0.0f }; ///< Least and most rise at the corners of the outline.

        float spin = 0.0f; ///< Radians per second about the anchor, counter-clockwise from above.

        /// One side of a boulder. Its corners are given from `origin`, which keeps them exact.
        struct Side {
            std::array<glm::vec3, 3> corners;
            glm::vec3 normal;
            float     offset; ///< Of its plane along the normal.
        };
        std::vector<Side> sides; ///< Empty for an upright shape. The outline then goes around all of it.
        glm::vec3 origin{ 0.0f };

        /// How much higher it is near a point.
        float riseAt(glm::vec2 point) const
        {
            return glm::clamp(glm::dot(slope, point - anchor), riseLimits.x, riseLimits.y);
        }
    };

    static constexpr float CELL_SIZE = 8.0f;

    template <typename Visit>
    static void forEachCell(glm::vec2 min, glm::vec2 max, Visit&& visit);

    /// Where a point lies in relation to an outline.
    struct Nearest {
        glm::vec2 outward;  ///< Unit direction away from the outline.
        float     distance; ///< Negative inside.
    };
    static Nearest nearestTo(const std::vector<glm::vec2>& outline, glm::vec2 point);

    static Shape makeShape(const ModelCollider& shape, const ModelInstance& instance);

    /// Calls `visit` with every grid cell that a prop's outline may lie in.
    template <typename Visit>
    static void forEachCellOf(const Shape& shape, Visit&& visit);

    /// Direction out of a prop towards the centre of a sphere, and the overlap (negative if apart).
    struct Touch {
        glm::vec3 normal;
        float     depth;
    };
    static Touch touchOf(const Shape& shape, const glm::vec3& centre, float radius);

    static Touch touchOfBoulder(const Shape& shape, const glm::vec3& centre, float radius);

    /// Adds the outline of the part of a boulder that a body cannot step over, if any.
    static void slice(const Shape& boulder, const Body& body, std::vector<Shape>& shapes);

    /// How far a circle must move to stop touching a shape, or zero if it is clear.
    static glm::vec2 separation(const Shape& shape, glm::vec2 centre, float radius);

    /// Adds the outline of the part of an ellipsoid between the body's feet and head, if any.
    static void slice(const Ellipsoid& ellipsoid, const Body& body, std::vector<Shape>& shapes);

    /// Pushes a body out of every upright shape it touches, and every mover. Returns `false` if it does not fit here.
    bool pushOut(glm::vec2& position, const Body& body, const std::vector<Shape>& movers, glm::vec2& velocity) const;

    std::vector<Shape> m_props;
    std::vector<std::uint32_t> m_freeProps; ///< Places in m_props that are empty.
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> m_cells; ///< Prop indices per grid cell.
    std::vector<Ellipsoid> m_movers;
};
