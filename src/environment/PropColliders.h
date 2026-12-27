/**
 * @file PropColliders.h
 * @brief Keeps moving bodies out of static props.
 */

#pragma once
#include <SFML/System/Vector2.hpp>
#include <cstdint>
#include <glm/glm.hpp>
#include <unordered_map>
#include <vector>

struct ModelCollider;
struct ModelInstance;

/**
 * @brief Upright shapes around placed props, looked up through a grid so that only
 *        nearby ones are checked.
 */
class PropColliders {
public:
    /// An upright cylinder standing in the way of props.
    struct Body {
        float radius; ///< Metres.
        float feet;   ///< World height of the bottom.
        float head;   ///< World height of the top.
    };

    /// Adds one collision shape of a placed prop.
    void add(const ModelCollider& shape, const ModelInstance& instance);

    void clear();

    /**
     * @brief Moves a body from one place towards another, sliding around props in the way.
     * @param from World X and Z where the move starts.
     * @param to World X and Z where it would end with nothing in the way.
     * @param[in,out] velocity Loses the part that pushes into a prop.
     * @return World X and Z where the body ends up.
     */
    sf::Vector2f slide(sf::Vector2f from, sf::Vector2f to, const Body& body, glm::vec3& velocity) const;

private:
    struct Shape {
        std::vector<glm::vec2> outline; ///< Convex, in world X and Z.
        float bottom;
        float top;
    };

    static constexpr float CELL_SIZE = 8.0f;

    template <typename Visit>
    static void forEachCell(glm::vec2 min, glm::vec2 max, Visit&& visit);

    /// Pushes a body out of every shape it touches. Returns `false` if it does not fit here.
    bool pushOut(glm::vec2& position, const Body& body, glm::vec2& velocity) const;

    std::vector<Shape> m_shapes;
    std::unordered_map<std::uint64_t, std::vector<std::uint32_t>> m_cells; ///< Shape indices per grid cell.
};
