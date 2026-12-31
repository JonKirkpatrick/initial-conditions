/**
 * @file BallPhysics.h
 * @brief The balls that carry the characters: collisions with each other, the terrain and props, and floating.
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
 * @brief One ball in the simulation.
 */
struct BallBody {
    SoAEntityHandle owner;
    glm::dvec3 position{0.0};  ///< Double precision: a slow ball moves less per step than a float can tell apart here.
    glm::dvec3 previous{0.0};  ///< Position one step earlier, for smooth drawing.
    glm::vec3  velocity{0.0f};
    glm::quat  orientation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::quat  previousOrientation{1.0f, 0.0f, 0.0f, 0.0f};
    glm::vec3  spin{0.0f};     ///< Axis times radians per second.
    glm::quat  attitude{1.0f, 0.0f, 0.0f, 0.0f}; ///< Orientation to turn to, if it holds one.
    glm::vec3  turning{0.0f};  ///< Like spin, but by the ball's own effort. Does not make it roll.
    glm::vec3  effort{0.0f};   ///< Acceleration by its own effort, such as flying. Only while it holds an attitude.
    float radius       = 1.0f; ///< Metres.
    float inverseMass  = 1.0f;
    float stillTime    = 0.0f; ///< Seconds spent resting.
    bool  holdsAttitude = false; ///< Keeps itself at an attitude, and awake. Otherwise it rolls freely.
    bool  softLanding = false; ///< Lands without bouncing back up.
    bool  strides = false;   ///< Feet carry it, so nothing fixed holds it back by rubbing along it.
    bool  tucked      = false; ///< Rolls on purpose, so with much less drag.
    bool  supported   = false; ///< Rests on or just hit something below it.
    bool  asleep    = false;   ///< Resting, so skipped until something disturbs it.
    bool  disturbed = false;   ///< Just woken, and about to wake whatever it touches.
    float      stillWater = -1.0e9f; ///< Height of the water where it last looked. Every ball looking at every step would take too long.
    glm::dvec2 lookedAt{1.0e9};      ///< World X and Z of that place.
    float submerged = 0.0f;    ///< Share of its volume under water. It floats at Settings::density.
    float stirring  = 0.0f;    ///< Speed through the water, in metres per second.
    float stirred   = 0.0f;    ///< Metres it moved through the water. Whoever draws the wake sets it back.
    bool  restless  = false;   ///< Touches something that may move away, so must not sleep.
};

/**
 * @brief Moves every ball in fixed steps, and settles their contacts one after another.
 */
class BallPhysics {
public:
    struct Settings {
        float bounciness = 0.55f; ///< Share of speed kept in a bounce [0, 1).
        float grip       = 0.6f;  ///< Friction. Balls slide instead of rolling on slopes much steeper than this.
        float rollDrag   = 0.15f; ///< Resistance to rolling. Balls rest on slopes no steeper than this.
        float gravity    = 9.81f;
        float density    = 0.35f; ///< Compared with water. Keeps the eyes just above it.
    };

    struct Ground {
        float     height;
        glm::vec3 normal;
    };
    using GroundQuery = std::function<Ground(float x, float z)>;

    /// What there is to stand on above the terrain, such as a bridge, for a ball whose centre is at a place.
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

        /// Whether a ball is too high up to touch the water.
        bool isOutOfReach(const BallBody& body) const
        {
            constexpr float RISE = 0.7f; // Metres that a river can rise at most until the ball looks again
            return body.position.y - body.radius > std::max(highest, body.stillWater + RISE);
        }
    };

    /// A ball falling into the water.
    struct Splash {
        glm::dvec3 place; ///< On the surface.
        float      radius;
        float      speed; ///< Metres per second.
    };

    static constexpr float STEP = 1.0f / 120.0f; ///< Seconds per step.

    int  add(const BallBody& body);

    /// Removes a body. The last one takes over its index.
    void remove(int index);

    /// Advances by a frame. Very long frames slow the balls down instead of taking ever more steps.
    void update(float dt, const GroundQuery& ground, const CollisionWorld& props, const Water* water = nullptr);

    /// Where to draw a body now, between its last two steps.
    glm::dvec3 drawPosition(int index) const;
    glm::quat  drawOrientation(int index) const;

    /// Makes a ball turn itself to an orientation and stay there until released.
    void holdAttitude(int index, const glm::quat& attitude, bool softLanding = false);
    void releaseAttitude(int index);

    /// Lets go like releaseAttitude(), and rolls far more easily until it next holds an attitude.
    void tuck(int index);

    /// Makes a ball accelerate itself until told otherwise. Holding still in the air takes as much as gravity.
    void setEffort(int index, const glm::vec3& acceleration);

    /// Adds to a ball's velocity, as if it kicked off from whatever it rests on.
    void pushOff(int index, const glm::vec3& velocity);

    /// Wakes every ball that reaches within a distance of a point, as something there is about to move.
    void disturb(const glm::dvec3& centre, float distance);

    std::vector<BallBody>&       bodies()       { return m_bodies; }
    const std::vector<BallBody>& bodies() const { return m_bodies; }
    const std::vector<Splash>&  splashes() const { return m_splashes; } ///< During the last update().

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
        float     approach = 0.0f; ///< Speed at which something fixed itself moves towards a, like a gate.
        float     impulse = 0.0f;
        glm::vec3 friction{0.0f}; ///< Impulse along the surface so far.
        glm::vec3 drag{0.0f};     ///< Angular impulse against rolling so far.
    };

    static void wake(BallBody& body);
    static void turnToAttitude(BallBody& body);
    void step(const GroundQuery& ground, const CollisionWorld& props, const Water* water);
    static float submergedShare(const BallBody& body, float waterHeight);
    void stayAfloat(BallBody& body, const Water::Surface& water);
    void findContacts(int index, const GroundQuery& ground, const CollisionWorld& props);
    void wakeTouched();
    void solveVelocities();
    void move();
    void updateSleep();

    float movableInverseMass(int index) const;
    float movableInverseInertia(int index) const;

    std::vector<BallBody> m_bodies;
    std::vector<int>     m_awake;
    std::vector<Contact> m_contacts;
    std::vector<Splash>  m_splashes;
    float m_unspentTime = 0.0f;
};
