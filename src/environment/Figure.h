/**
 * @file Figure.h
 * @brief Poses a character that has arms and legs.
 */

#pragma once
#include "environment/Animal.h"

#include <array>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <vector>

class Model;

/**
 * @brief Walks, runs, jumps, rolls, swims and sits, wherever something else moves it.
 *
 * It follows a ball, such as a CharacterControl moves through the physics. Only what it looks like is decided here.
 * Feet that carry it stay where they are on the ground. Its proportions come from its model.
 * It knows nothing about who plays it, so there can be any number.
 */
class Figure {
public:
    using Joint = Animal::Joint;

    /// Objects of the model, each with its origin at the joint it turns about. At rest it stands with straight arms and legs.
    /// Nobody has all of them. A cap lies on its side in the model, with its top to the right, as parts can only be stretched that way.
    enum Part { Body, Hair, HairFlat, Cap, CaseR, CaseL, WingR, WingL, FeelerR, FeelerL, ArmR, ArmL, ForeR, ForeL, HandR, HandL, FistR, FistL,
                ThighR, ThighL, PadR, PadL, ShinR, ShinL, FootR, FootL, PART_COUNT };
    static constexpr std::array<const char*, PART_COUNT> PART_NAMES{
        "Body", "Hair", "HairFlat", "Cap", "CaseR", "CaseL", "WingR", "WingL", "FeelerR", "FeelerL",
        "ArmR", "ArmL", "ForeR", "ForeL", "HandR", "HandL", "FistR", "FistL",
        "ThighR", "ThighL", "PadR", "PadL", "ShinR", "ShinL", "FootR", "FootL" };

    /// Where the model has its joints.
    struct Frame {
        std::array<glm::vec3, PART_COUNT> joints{};
        glm::vec3 eye{ 0.0f }; ///< Middle of the right one.

        static Frame of(const Model& model);
    };

    /// Metres and seconds.
    struct Settings {
        float stride     = 0.42f; ///< Of two steps, when it goes very slowly.
        float strideGain = 0.20f; ///< How much longer that is for each metre per second.
        float runs       = 3.6f;  ///< Speed at which it runs rather than walks.
        float lean       = 0.28f; ///< Radians forwards at that speed and above.
        float rollRadius = 0.36f; ///< Of the ball it makes of itself.
        float seated     = 0.537f; ///< Middle of its body above the seat.
        float capHeight  = 0.29f;  ///< From the joint of a cap to its top.
        float capPressed = 0.55f;  ///< Share of that when it bounces on it.
    };

    /// Where it sits, and what it holds on to there. World.
    struct Seat {
        glm::vec3 place;
        std::array<glm::vec3, 2> grips; ///< For the right hand and the left one.
        std::array<glm::vec3, 2> ways;  ///< Where those hands point.
        float in = 1.0f;                ///< 0 beside the vehicle, 1 in the seat.
    };

    /// What moves it.
    struct Ball {
        glm::vec3 centre{ 0.0f };
        float     radius = 0.43f;
        glm::vec3 velocity{ 0.0f };
        glm::quat attitude{ 1.0f, 0.0f, 0.0f, 0.0f };
        glm::vec2 heading{ 0.0f, -1.0f }; ///< Where it means to face, as world X and Z.
        bool onGround = true;
        bool rolls    = false;
        bool swims    = false;
        bool dives    = false; ///< Swims below the surface.
        bool crouches = false;
        bool onCap    = false; ///< Bounces upside down.
        bool glides   = false; ///< With its wings open.
        bool pressed  = false; ///< With all its weight on the cap.
        std::optional<Seat> seat;
    };

    /// A foot that came down.
    struct Step {
        glm::vec3 place;
        bool      isLeft;
        float     force; ///< 0 to 1.
    };

    using Height = std::function<float(float x, float z)>; ///< Of whatever there is to stand on.

    Figure(const Frame& frame, const Settings& settings, const Ball& ball);

    /// Call once per frame, after the ball has moved.
    void update(const Ball& ball, const Height& height, float dt);

    const std::array<Joint, PART_COUNT>& joints() const { return m_joints; } ///< A scale of 0 leaves out a part.
    const std::vector<Step>& steps() const { return m_steps; } ///< During the last update().

    /// World position of a point that the model has on its body.
    glm::vec3 onBody(const glm::vec3& point) const;

    Settings settings;

private:
    enum Doing { Ground, Air, Rolling, Swimming, Sitting, Capped, Gliding, DOING_COUNT };

    /// One arm, as if it were the right one.
    struct Arm {
        glm::vec3 wrist{ 0.0f }; ///< From the shoulder, in lengths of the arm.
        glm::vec3 way{ 0.0f };   ///< Where the hand points.
        glm::vec3 palm{ 0.0f };  ///< Where the palm faces.
        glm::vec3 elbow{ 0.0f }; ///< Which way that sticks out.
    };

    /// One leg.
    struct Leg {
        glm::vec3 ankle{ 0.0f }; ///< From the middle of the body before that leans, in metres.
        float     toes = 0.0f;   ///< Radians they point up.
        float     out  = 0.0f;   ///< Radians they point outwards.
    };

    /// Where everything is. X is to the right, and -Z ahead.
    struct Pose {
        glm::vec3 centre{ 0.0f }; ///< Middle of the body, from the middle of the ball.
        float     lean = 0.0f;    ///< Radians forwards.
        float     tilt = 0.0f;    ///< Radians to the right.
        float     twist = 0.0f;   ///< Radians to the left.
        glm::vec3 knee{ 0.0f };   ///< Which way the right one sticks out.
        std::array<Arm, 2> arms;
        std::array<Leg, 2> legs;

        void add(const Pose& other, float share);
    };

    static Arm arm(const glm::vec3& wrist, const glm::vec3& way, const glm::vec3& palm, const glm::vec3& elbow);
    static Arm mixed(const Arm& a, const Arm& b, float share);
    glm::vec3 ankleAt(float apart, float ahead, float up, float body) const;

    void decide(const Ball& ball, float dt);
    void step(const Ball& ball, float dt);
    Pose onGround(const Ball& ball, const Height& height, float dt);
    Pose inAir(const Ball& ball) const;
    Pose rolling() const;
    Pose capped(const Ball& ball) const;
    Pose gliding(const Ball& ball) const;
    void placeWings(const glm::vec3& centre, const glm::quat& leans);
    Pose swimming(const Ball& ball) const;
    Pose sitting(const Ball& ball) const;
    void place(const Pose& pose, const Ball& ball);

    Frame     m_frame;
    float     m_radius;          ///< Of the body.
    float     m_hipDown;         ///< From the middle of the body down to the hips.
    float     m_standing;        ///< Middle of the body above the ground.
    float     m_sole;            ///< Ankle above the ground.
    glm::vec2 m_arm, m_leg;      ///< Lengths of their two halves.

    std::array<Joint, PART_COUNT> m_joints{};
    std::array<float, DOING_COUNT> m_share{}; ///< Of each thing it does, as one goes over into another.
    std::vector<Step> m_steps;

    glm::quat m_facing{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec2 m_pace{ 0.0f };     ///< To the right and ahead, smoothed.
    glm::vec2 m_push{ 0.0f };     ///< Likewise, how it speeds up.
    float     m_phase   = 0.0f;   ///< Of two steps, from 0 to 1. The right foot comes down at 0.
    float     m_moving  = 0.0f;   ///< 0 while it stands, 1 while it goes somewhere.
    float     m_turning = 0.0f;   ///< Radians per second to the left.
    float     m_rolled  = 0.0f;   ///< Radians since it was last upright.
    float     m_rollPace = 0.0f;  ///< Radians per second.
    bool      m_flips   = false;  ///< Turns over because of its cap, and not in a roll.
    float     m_wings   = 0.0f;   ///< 0 closed, 1 open. They go a little too far at first.
    float     m_wingPace = 0.0f;
    float     m_feelers = 0.0f;   ///< Radians that its feelers bend back.
    float     m_feelerPace = 0.0f;
    float     m_squash  = 1.0f;   ///< Height of the cap, as a share of what it is at rest. It wobbles.
    float     m_squashPace = 0.0f;
    float     m_crouch  = 0.0f;   ///< 0 upright, 1 crouching.
    float     m_sink    = 0.0f;   ///< Metres its knees give way after a landing.
    float     m_sinkPace = 0.0f;
    float     m_lowered = 0.0f;   ///< Metres that the ground is away from the ball.
    float     m_fall    = 0.0f;   ///< Metres per second, just before it landed.
    float     m_time    = 0.0f;
    bool      m_wasOnGround = true;
};
