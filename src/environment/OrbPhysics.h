/**
 * @file OrbPhysics.h
 * @brief Bouncing orbs: collisions with each other, the terrain, props and the player.
 */

#pragma once
#include "ecs/SoAEntityManager.hpp"
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <vector>

class CollisionWorld;

/**
 * @brief One ellipsoid of an orb's true shape, in the orb's own axes and in units of its radius.
 */
struct OrbPart {
    glm::vec3 centre;
    glm::mat3 semiAxes; ///< Columns are the semi-axes.
};

/**
 * @brief One orb in the simulation. A sphere, except that its true shape rests on the terrain.
 */
struct OrbBody {
    SoAEntityHandle owner;
    glm::dvec3 position{0.0};  ///< Double precision: a slow orb moves less per step than a float can tell apart here.
    glm::dvec3 previous{0.0};  ///< Position one step earlier, for smooth drawing.
    glm::vec3  velocity{0.0f};
    glm::quat  orientation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::quat  previousOrientation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3  spin{0.0f};     ///< Axis times radians per second.
    glm::quat  attitude{1.0f, 0.0f, 0.0f, 0.0f}; ///< Orientation to turn to, if it holds one.
    glm::vec3  turning{0.0f};  ///< Like spin, but by the orb's own effort. Does not make it roll.
    glm::vec3  effort{0.0f};   ///< Acceleration by its own effort, such as flying. Only while it holds an attitude.
    const std::vector<OrbPart>* parts = nullptr; ///< True shape, or null for a plain sphere.
    float radius       = 1.0f; ///< Against other orbs and props.
    float groundRadius = 1.0f; ///< Against the terrain. Scales the parts, if there are any.
    float playerRadius = 1.0f; ///< Against the player.
    float inverseMass  = 1.0f;
    float stillTime    = 0.0f; ///< Seconds spent resting.
    bool  holdsAttitude = false; ///< Keeps itself at an attitude, and awake. Otherwise it rolls freely.
    bool  softLanding = false; ///< Lands without bouncing back up.
    bool  strides = false;   ///< Feet carry it, so nothing fixed holds it back by rubbing along it.
    bool  tucked      = false; ///< Rolls on purpose, so with much less drag.
    bool  supported   = false; ///< Rests on or just hit something below it.
    bool  asleep    = false;   ///< Resting, so skipped until something disturbs it.
    bool  disturbed = false;   ///< Just woken, and about to wake whatever it touches.
    bool  startled  = false;   ///< Tossed, shoved by the player or hit by another orb. Stays set until cleared.
    bool  shoved    = false;   ///< It was the player who startled it.
    glm::dvec3 startledFrom{0.0}; ///< Where that came from.
    float      stillWater = -1.0e9f; ///< Height of the water where it last looked. Every orb looking at every step would take too long.
    glm::dvec2 lookedAt{1.0e9};      ///< World X and Z of that place.
    float submerged = 0.0f;    ///< Share of its volume under water. It floats at Settings::density.
    float stirring  = 0.0f;    ///< Speed through the water, in metres per second.
    float stirred   = 0.0f;    ///< Metres it moved through the water. Whoever draws the wake sets it back.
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
        float grip       = 0.6f;  ///< Friction. Orbs slide instead of rolling on slopes much steeper than this.
        float rollDrag   = 0.15f; ///< Resistance to rolling. Orbs rest on slopes no steeper than this.
        float gravity    = 9.81f;
        float density    = 0.35f; ///< Compared with water. Keeps the eyes just above it.
    };

    struct Ground {
        float     height;
        glm::vec3 normal;
    };
    using GroundQuery = std::function<Ground(float x, float z)>;

    /// What there is to stand on above the terrain, such as a bridge, for an orb whose centre is at a place.
    using PlatformQuery = std::function<std::optional<Ground>(const glm::vec3& centre)>;

    /// The sea, waves included.
    struct Water {
        struct Surface {
            float     height;
            glm::vec3 normal;
            glm::vec3 velocity; ///< Of the water there, in metres per second.
        };
        std::function<Surface(float x, float z)> at;
        float highest = 0.0f; ///< No wave reaches above this.
        std::function<float(float x, float z)> stillAt; ///< Without waves, but with lakes and rivers. Only the sea if empty.

        /// Whether an orb is too high up to touch the water.
        bool isOutOfReach(const OrbBody& body) const
        {
            constexpr float RISE = 0.7f; // Metres that a river can rise at most until the orb looks again
            return body.position.y - body.groundRadius > std::max(highest, body.stillWater + RISE);
        }
    };

    /// Upright capsule that orbs bounce off, and that can push them along.
    struct Player {
        glm::dvec3 feet;
        float radius;
        float height;
        glm::vec2 walking{0.0f}; ///< World X and Z velocity it is trying to move at.
    };

    /// An orb coming down hard on the terrain.
    struct Landing {
        int   index;
        float speed; ///< Metres per second.
    };

    /// An orb falling into the water.
    struct Splash {
        glm::dvec3 place; ///< On the surface.
        float      radius;
        float      speed; ///< Metres per second.
    };

    static constexpr float STEP = 1.0f / 120.0f; ///< Seconds per step.

    int  add(const OrbBody& body);

    /// Removes a body. The last one takes over its index.
    void remove(int index);

    /// Advances by a frame. Very long frames slow the orbs down instead of taking ever more steps.
    void update(float dt, const GroundQuery& ground, const CollisionWorld& props, const Player& player,
                const Water* water = nullptr);

    /// Where to draw a body now, between its last two steps.
    glm::dvec3 drawPosition(int index) const;
    glm::quat  drawOrientation(int index) const;

    /// Makes an orb turn itself to an orientation and stay there until released.
    void holdAttitude(int index, const glm::quat& attitude, bool softLanding = false);
    void releaseAttitude(int index);

    /// Lets go like releaseAttitude(), and rolls far more easily until it next holds an attitude.
    void tuck(int index);

    /// Makes an orb accelerate itself until told otherwise. Holding still in the air takes as much as gravity.
    void setEffort(int index, const glm::vec3& acceleration);

    /// Adds to an orb's velocity, as if it kicked off from whatever it rests on.
    void pushOff(int index, const glm::vec3& velocity);

    /// Throws every orb within a distance into the air.
    void toss(const glm::dvec3& centre, float distance, float speed);

    /// Wakes every orb that reaches within a distance of a point, as something there is about to move.
    void disturb(const glm::dvec3& centre, float distance);

    std::vector<OrbBody>&       bodies()       { return m_bodies; }
    const std::vector<OrbBody>& bodies() const { return m_bodies; }
    const std::vector<Landing>& landings() const { return m_landings; } ///< During the last update().
    const std::vector<Splash>&  splashes() const { return m_splashes; } ///< Likewise.
    int awakeCount()   const { return static_cast<int>(m_awake.size()); }
    int contactCount() const { return static_cast<int>(m_contacts.size()); }

    Settings      settings;
    PlatformQuery platform; ///< May be empty.

private:
    struct Contact {
        int       a;
        int       b;       ///< Other body, or -1 for something fixed.
        glm::vec3 normal;  ///< Towards body a.
        float     depth;   ///< Overlap in metres; negative if only close.
        float     armA;    ///< Distance from the centre of a to the contact.
        float     armB    = 0.0f;
        float     bounce  = 0.0f; ///< Separation speed to reach.
        bool      slippery = false; ///< No friction.
        bool      pushing = false; ///< The player leaning on a, at a limited strength.
        float     approach = 0.0f; ///< Speed at which something fixed itself moves towards a, like a gate.
        float     impulse = 0.0f;
        glm::vec3 friction{0.0f}; ///< Impulse along the surface so far.
        glm::vec3 drag{0.0f};     ///< Angular impulse against rolling so far.
    };

    /// Copy of a body kept in cell order, so that neighbours are close together in memory.
    struct Entry {
        glm::vec3    position; ///< Relative to m_origin.
        float        radius;
        glm::ivec2   cell;
        std::int32_t index;
    };

    /// The player's reach towards an orb: direction to it, and overlap in metres (negative if apart).
    struct PlayerGap {
        glm::vec3 normal;
        float     reach; ///< From the orb's centre to its surface.
        float     depth;
    };
    static PlayerGap playerGap(const OrbBody& body, const Player& player);
    static bool      isPushed(const OrbBody& body, const Player& player);

    static void wake(OrbBody& body);
    static void startle(OrbBody& body, const glm::dvec3& from);
    static void turnToAttitude(OrbBody& body);
    void step(const GroundQuery& ground, const CollisionWorld& props, const Player& player, const Water* water);
    static float submergedShare(const OrbBody& body, float waterHeight);
    void stayAfloat(OrbBody& body, const Water::Surface& water);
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
    float         movableInverseInertia(int index) const;
    /// How far an orb's true shape extends on the side facing a surface with this normal.
    static float  reachAgainst(const OrbBody& body, const glm::vec3& normal);

    std::vector<OrbBody> m_bodies;
    std::vector<int>     m_awake;
    std::vector<Contact> m_contacts;
    std::vector<Landing> m_landings;
    std::vector<Splash>  m_splashes;
    std::vector<std::vector<Contact>> m_threadContacts;
    float m_unspentTime = 0.0f;

    glm::dvec3                 m_origin{0.0};
    float                      m_cellSize = 1.0f;
    std::vector<std::uint32_t> m_bucketStart;
    std::vector<std::uint32_t> m_bucket;
    std::vector<Entry>         m_entries;
};
