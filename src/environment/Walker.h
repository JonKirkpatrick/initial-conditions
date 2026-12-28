/**
 * @file Walker.h
 * @brief A two-legged vehicle that puts its feet on the ground as it goes.
 */

#pragma once
#include <array>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

class Model;

/**
 * @brief Moves one walker and works out where all of its parts are.
 *
 * A foot that is down stays where it is until it is lifted, and the legs bend to suit. It knows nothing
 * about who rides it, so there can be any number of them.
 */
class Walker {
public:
    /// The separate parts of the model. Those in pairs have the left one first.
    enum Part { Body, ThighL, ThighR, ShinL, ShinR, FootL, FootR, GunL, GunR, PART_COUNT };
    static constexpr std::array<const char*, PART_COUNT> PART_NAMES{
        "Walker", "ThighL", "ThighR", "ShinL", "ShinR", "FootL", "FootR", "GunL", "GunR" };

    /// Where the joints are in the model, standing at its origin and facing -Z.
    struct Frame {
        std::array<glm::vec3, PART_COUNT> joints{}; ///< What each part turns about.
        glm::vec3 seat{ 0.0f, 1.0f, 0.0f };         ///< Underneath whoever sits in it.

        static Frame of(const Model& model);
    };

    struct Joint {
        glm::vec3 position; ///< World.
        glm::quat rotation;
    };

    /// What the driver asks for.
    struct Wish {
        glm::vec2 way{ 0.0f };          ///< To the right and ahead, no longer than 1.
        glm::vec2 facing{ 0.0f, -1.0f }; ///< World X and Z to turn to.
        float     aim  = 0.0f;          ///< Radians upwards, for the guns.
        bool      run  = false;
        bool      jump = false;
    };

    /// What it walks on and runs into.
    struct World {
        std::function<float(float x, float z)>     height;
        std::function<glm::vec3(float x, float z)> normal;
        /// Moves over the ground from one place towards another, and returns where it gets to.
        std::function<glm::vec2(glm::vec2 from, glm::vec2 to, float dt, glm::vec3& velocity)> slide;
        float seaLevel = -1.0e9f;
    };

    /// A foot that came down.
    struct Step {
        glm::vec3 place;
        bool      isLeft;
        float     force; ///< 0 to 1.
    };

    /// Metres and seconds.
    struct Settings {
        float walkSpeed  = 3.5f;
        float runSpeed   = 8.0f;
        float sideways   = 0.65f; ///< Share of those speeds, also for going backwards.
        float grip       = 11.0f; ///< Change of speed per second.
        float turnSpeed  = 3.6f;  ///< Radians per second.
        float jumpKick   = 5.6f;
        float gravity    = 13.0f;
        float deepest    = 0.75f; ///< Of the water it wades into.
    };

    static constexpr float RADIUS = 0.72f; ///< Metres of room it needs around its centre.
    static constexpr float HEIGHT = 1.5f;

    Walker(const Frame& frame, const glm::vec3& place, glm::vec2 heading, const World& world);

    void update(const Wish& wish, const World& world, float dt);

    const glm::vec3& position() const { return m_position; } ///< On the ground below it.
    const glm::vec3& velocity() const { return m_velocity; }
    glm::vec2 heading()   const;
    bool      isInAir()   const { return m_isInAir; }
    bool      isResting() const { return m_isResting; } ///< Nothing about it moves any more.

    const std::array<Joint, PART_COUNT>& joints() const { return m_joints; }
    const std::vector<Step>&             steps()  const { return m_steps; } ///< During the last update().

    /// World position of a point given in the model, on the body.
    glm::vec3 onBody(const glm::vec3& point) const { return m_joints[Body].position + m_joints[Body].rotation * point; }
    const Frame& frame() const { return m_frame; }

    float sway() const { return m_sway; } ///< Metres the body is above its usual height, through walking and landing.

    Settings settings;

private:
    struct Leg {
        glm::vec3 foot{ 0.0f };         ///< Bottom of the foot, below the ankle.
        glm::vec3 up{ 0.0f, 1.0f, 0.0f }; ///< Out of the ground there.
        float     yaw    = 0.0f;        ///< Radians, counter-clockwise from north.
        float     pitch  = 0.0f;        ///< Radians the toes are up.
        bool      swings = false;
        float     swung  = 0.0f;        ///< Share of the way to where it comes down.
        glm::vec3 from{ 0.0f };         ///< Where it was lifted.
        float     fromYaw = 0.0f;
    };

    void advance(const Wish& wish, const World& world, float dt);
    void moveOver(const Wish& wish, const World& world, float dt);
    void moveFeet(const World& world, float dt);
    void swing(Leg& leg, int side, const World& world, float left, float ahead, float lift, float dt);
    void carryBody(const World& world, float dt);
    void bend();

    glm::vec2 restingPlace(int side) const; ///< World X and Z where a foot stands when the walker does.
    void lift(Leg& leg) const;
    void putDown(Leg& leg, int side, const World& world, float force);

    Frame     m_frame;
    glm::vec3 m_position;
    glm::vec3 m_velocity{ 0.0f };
    float     m_yaw;                ///< Radians, counter-clockwise from north.
    float     m_aim       = 0.0f;
    bool      m_isInAir   = false;
    bool      m_isResting = false;
    bool      m_jumpWasHeld = false;

    std::array<Leg, 2> m_legs;
    float m_phase  = 0.0f;          ///< Of the stride, 0 to 1. The right foot comes down at 0, the left one at a half.
    bool  m_strides = false;
    float m_effort = 0.0f;          ///< 0 standing, 1 striding.
    float m_haste  = 0.0f;          ///< 0 walking, 1 running.
    float m_duty   = 0.62f;         ///< Share of the stride that a foot is down.
    float m_squat  = 0.0f;          ///< Metres the body is pushed up. Less than 0 after landing.
    float m_squatPace = 0.0f;
    float m_sway   = 0.0f;
    float m_lean   = 0.0f;          ///< Radians the nose is up.
    float m_tilt   = 0.0f;          ///< Radians it leans to the left.
    glm::vec2 m_gained{ 0.0f };     ///< Change of speed per second, to the right and ahead.

    std::array<Joint, PART_COUNT> m_joints;
    std::vector<Step>             m_steps;
};
