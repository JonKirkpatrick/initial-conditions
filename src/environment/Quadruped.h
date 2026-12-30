/**
 * @file Quadruped.h
 * @brief An animal that walks and gallops on four long legs: deer, moose, bears, foxes and the like.
 */

#pragma once
#include "environment/Animal.h"
#include <array>

class Model;

/**
 * @brief Walks one animal over the land and works out where all of its parts are.
 *
 * A foot that is down stays where it is until it is lifted, and the legs bend to suit.
 */
class Quadruped : public Animal {
public:
    /// The separate parts of the model. Those in pairs have the left one first. Hind legs are Thigh, Shin and Foot, front legs Arm, Fore and Hand.
    enum Part { Rump, Chest, Neck, Head, Tail, EarL, EarR, ThighL, ThighR, ShinL, ShinR, FootL, FootR, ArmL, ArmR, ForeL, ForeR, HandL, HandR, PART_COUNT };
    static constexpr std::array<const char*, PART_COUNT> PART_NAMES{
        "Rump", "Chest", "Neck", "Head", "Tail", "EarL", "EarR", "ThighL", "ThighR", "ShinL", "ShinR", "FootL", "FootR",
        "ArmL", "ArmR", "ForeL", "ForeR", "HandL", "HandR" };

    /// Where things are in the model, standing at its origin and facing -Z.
    struct Frame {
        std::array<glm::vec3, PART_COUNT> joints{}; ///< What each part turns about.
        glm::vec3 eye{ 0.0f }; ///< Middle of the right eye.
        glm::vec3 toe{ 0.0f }; ///< Where the right hind foot touches the ground.
        glm::vec3 paw{ 0.0f }; ///< Where the right front foot does.

        static Frame of(const Model& model);
    };

    /// Metres, seconds and radians.
    struct Settings {
        float walkSpeed = 1.1f;
        float walkTime  = 1.1f;  ///< For all four feet to take a step.
        float runSpeed  = 7.0f;  ///< While it flees.
        float runTime   = 0.52f;
        float turnSpeed = 1.6f;  ///< Walking. Twice that when it runs.
        float gains     = 5.0f;  ///< Change of speed per second.
        float bounds    = 1.0f;  ///< How much the body rocks when it gallops.
        float neckDown  = 1.2f;  ///< The neck turns down to graze.
        float headDown  = 0.2f;  ///< The slope of its face then.
        float neckUp    = 0.15f; ///< The neck goes up to look around.
        float radius    = 0.5f;  ///< Of the room it needs around its middle.
        float height    = 1.5f;
        bool  flatFeet  = false; ///< Walks on its whole soles, as a bear does.
    };

    /// @param seed Every animal should have another, or they all do the same.
    Quadruped(const Frame& frame, const Settings& settings, const Habits& habits, glm::vec2 place, glm::vec2 heading,
              std::uint32_t seed, const World& world);

    void update(const World& world, float dt) override;

    std::span<const Joint> joints() const override { return m_joints; }
    const Joint& head()             const override { return m_joints[Head]; }
    float radius()                  const override { return settings.radius; }
    float height()                  const override { return settings.height; }
    float speed()                   const { return m_speed; }

    Settings settings;

private:
    /// Of one leg. The first two are hind legs.
    struct Leg {
        glm::vec3 place{ 0.0f };  ///< Where it touches the ground, or would.
        glm::vec3 from{ 0.0f };   ///< Where it was lifted.
        bool      isDown = true;
        float     swung  = 0.0f;  ///< Share of the way.
        float     slope  = 0.0f;  ///< Radians the toes point up.
        float     since  = 0.0f;  ///< Share of the stride since it should have come down.
    };
    static constexpr int LEGS = 4;

    void advance(const World& world, float dt);
    void go(const World& world, float dt);
    void step(const World& world, float dt);
    void pose(const World& world, float dt);

    float landsAt(int leg) const; ///< Share of the stride at which a foot comes down.
    float stance() const;         ///< Share of the stride for which a foot is down.
    float period() const;         ///< Seconds for a stride. Shorter if its legs could not reach that far.
    glm::vec3 rest(int leg) const;

    Frame m_frame;
    float m_speed = 0.0f;
    float m_phase = 0.0f;         ///< Of the stride, 0 to 1. The left hind foot comes down at 0.
    float m_haste = 0.0f;         ///< 0 walking, 1 galloping.
    std::array<Leg, LEGS> m_legs;

    // For the pose
    float m_grazes = 0.0f;        ///< 0 to 1.
    float m_alert  = 0.0f;        ///< 0 to 1.
    float m_ground = 0.0f;        ///< Height of the ground below it, smoothed.
    float m_tilt   = 0.0f;        ///< Radians it goes uphill, smoothed.
    float m_drop   = 0.0f;        ///< Metres the body is lower, so that its legs can reach.
    float m_look   = 0.0f;        ///< Radians its head is turned to the left.
    std::array<float, 2> m_twitch{}; ///< Of each ear, from 1 down to 0.

    std::array<Joint, PART_COUNT> m_joints;
};
