/**
 * @file OrbPhysics.h
 * @brief Bouncing orbs: collisions with each other, the terrain, props and the player.
 */

#pragma once
#include "ecs/SoAEntityManager.hpp"
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <vector>

class CollisionWorld;

/**
 * @brief One orb in the simulation, treated as a sphere.
 */
struct OrbBody {
    SoAEntityHandle owner;
    glm::dvec3 position{0.0};  ///< Double precision: a slow orb moves less per step than a float can tell apart here.
    glm::dvec3 previous{0.0};  ///< Position one step earlier, for smooth drawing.
    glm::vec3  velocity{0.0f};
    float radius       = 1.0f; ///< Against other orbs and props.
    float groundRadius = 1.0f; ///< Against the terrain.
    float playerRadius = 1.0f; ///< Against the player.
    float inverseMass  = 1.0f;
    float stillTime    = 0.0f; ///< Seconds spent resting.
    bool  carried   = false;   ///< Moved by something else, such as hovering. Solid, but never pushed.
    bool  asleep    = false;   ///< Resting, so skipped until something disturbs it.
    bool  disturbed = false;   ///< Just woken, and about to wake whatever it touches.
    bool  restless  = false;   ///< Touches something that may move away, so must not sleep.
};

/**
 * @brief Moves every orb near the player in fixed steps.
 *
 * A flat grid, rebuilt each step, finds the orbs that touch. Contacts are then settled one
 * after another in a fixed order, so results do not depend on the number of threads.
 */
class OrbPhysics {
public:
    struct Settings {
        float bounciness = 0.55f; ///< Share of speed kept in a bounce [0, 1).
        float grip       = 0.35f; ///< Friction. Orbs rest on slopes no steeper than this.
        float gravity    = 9.81f;
    };

    struct Ground {
        float     height;
        glm::vec3 normal;
    };
    using GroundQuery = std::function<Ground(float x, float z)>;

    /// Upright capsule the orbs bounce off.
    struct Player {
        glm::dvec3 feet;
        float radius;
        float height;
    };

    static constexpr float STEP = 1.0f / 120.0f; ///< Seconds per step.

    int  add(const OrbBody& body);

    /// Removes a body. The last one takes over its index.
    void remove(int index);

    /// Advances by a frame. Very long frames slow the orbs down instead of taking ever more steps.
    void update(float dt, const GroundQuery& ground, const CollisionWorld& props, const Player& player);

    /// Where to draw a body now, between its last two steps.
    glm::dvec3 drawPosition(int index) const;

    /// Throws every orb within a distance into the air.
    void toss(const glm::dvec3& centre, float distance, float speed);

    std::vector<OrbBody>&       bodies()       { return m_bodies; }
    const std::vector<OrbBody>& bodies() const { return m_bodies; }
    int awakeCount()   const { return static_cast<int>(m_awake.size()); }
    int contactCount() const { return static_cast<int>(m_contacts.size()); }

    Settings settings;

private:
    struct Contact {
        int       a;
        int       b;       ///< Other body, or -1 for something fixed.
        glm::vec3 normal;  ///< Towards body a.
        float     depth;   ///< Overlap in metres; negative if only close.
        float     bounce  = 0.0f; ///< Separation speed to reach.
        float     impulse = 0.0f;
    };

    /// Copy of a body kept in cell order, so that neighbours are close together in memory.
    struct Entry {
        glm::vec3    position; ///< Relative to m_origin.
        float        radius;
        glm::ivec2   cell;
        std::int32_t index;
    };

    void step(const GroundQuery& ground, const CollisionWorld& props, const Player& player);
    void buildGrid();
    void findContacts(int index, const GroundQuery& ground, const CollisionWorld& props,
                      const Player& player, std::vector<Contact>& contacts);
    void wakeTouched();
    void solveVelocities();
    void move();
    void updateSleep();

    glm::ivec2    cellOf(const glm::vec3& position) const;
    std::uint32_t bucketOf(glm::ivec2 cell) const;
    float         movableInverseMass(int index) const;

    std::vector<OrbBody> m_bodies;
    std::vector<int>     m_awake;
    std::vector<Contact> m_contacts;
    std::vector<std::vector<Contact>> m_threadContacts;
    float m_unspentTime = 0.0f;

    glm::dvec3                 m_origin{0.0};
    float                      m_cellSize = 1.0f;
    std::vector<std::uint32_t> m_bucketStart;
    std::vector<std::uint32_t> m_bucket;
    std::vector<Entry>         m_entries;
};
