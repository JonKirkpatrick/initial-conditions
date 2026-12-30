/**
 * @file Hare.h
 * @brief A hare that sits, grazes, hops about, and runs from whoever comes too close.
 */

#pragma once
#include "environment/Animal.h"
#include <array>

class Model;

/**
 * @brief Moves one hare in hops, and works out where all of its parts are.
 *
 * A foot that is down stays where it is until it is lifted, and the legs bend to suit.
 */
class Hare : public Animal {
public:
    /// The separate parts of the model. Those in pairs have the left one first.
    enum Part { Rump, Chest, Head, Tail, EarL, EarR, ThighL, ThighR, ShinL, ShinR, FootL, FootR, ArmL, ArmR, HandL, HandR, PART_COUNT };
    static constexpr std::array<const char*, PART_COUNT> PART_NAMES{
        "Rump", "Chest", "Head", "Tail", "EarL", "EarR", "ThighL", "ThighR", "ShinL", "ShinR", "FootL", "FootR", "ArmL", "ArmR", "HandL", "HandR" };

    /// Where things are in the model, sitting at its origin and facing -Z.
    struct Frame {
        std::array<glm::vec3, PART_COUNT> joints{}; ///< What each part turns about.
        glm::vec3 eye{ 0.0f }; ///< Middle of the right eye.
        glm::vec3 toe{ 0.0f }; ///< Tip of the right hind foot, on the ground.
        glm::vec3 paw{ 0.0f }; ///< Middle of the right front paw.

        static Frame of(const Model& model);
    };

    /// Metres and seconds.
    struct Settings {
        float stride     = 1.05f; ///< Length of a hop when nothing is the matter.
        float hopTime    = 0.62f;
        float fleeStride = 2.3f;
        float fleeTime   = 0.44f;
    };

    static constexpr float RADIUS = 0.35f; ///< Metres of room it needs around its centre.
    static constexpr float HEIGHT = 1.0f;  ///< Metres, without most of its ears.

    /// @param seed Every hare should have another, or they all do the same.
    Hare(const Frame& frame, const Habits& habits, glm::vec2 place, glm::vec2 heading, std::uint32_t seed, const World& world);

    void update(const World& world, float dt) override;

    bool  isHopping() const { return m_hops; }
    std::span<const Joint> joints() const override { return m_joints; }
    const Joint& head()   const override { return m_joints[Head]; }
    float        radius() const override { return RADIUS; }
    float        height() const override { return HEIGHT; }

    Settings settings;

private:
    /// Of one leg. The first two are hind legs.
    struct Paw {
        glm::vec3 place{ 0.0f };  ///< Where it touches the ground, or would.
        glm::vec3 from{ 0.0f };   ///< Where it was lifted.
        bool      isDown = true;
        float     span   = 0.0f;  ///< Share of a hop between lifting it and putting it down, or 0 for a step while sitting.
        float     swung  = 0.0f;  ///< Share of the way.
        float     slope  = 0.0f;  ///< Radians the toes of a hind foot point up.
    };
    static constexpr int PAWS = 4;

    void advance(const World& world, float dt);
    void hop(const World& world, float dt);
    void sit(const World& world, float dt);
    void pose(const World& world, float dt);

    float stanceOf(bool hind) const;  ///< Metres it goes on over a paw that is down.
    float landsAt(int paw) const;     ///< Share of the hop at which a paw comes down.
    float landsAhead(bool hind) const; ///< Metres in front of the middle where it does.
    float beginsAt() const;           ///< Share of the hop in which it is like sitting.
    glm::vec2 restingPlace(int paw) const;

    Frame m_frame;
    bool  m_hops    = false;
    bool  m_stops   = false;          ///< Sits down after this hop.
    float m_phase   = 0.0f;           ///< Of the hop, 0 to 1. The hind feet come down at 0.
    float m_stride  = 1.0f;           ///< Metres.
    float m_time    = 0.6f;           ///< Seconds for one hop.
    float m_settles = 0.0f;           ///< Seconds left in which the body comes to rest over its feet.
    std::array<Paw, PAWS> m_paws;

    // For the pose
    float m_effort = 0.0f;            ///< 0 sitting, 1 hopping.
    float m_grazes = 0.0f;            ///< 0 to 1.
    float m_alert  = 0.0f;            ///< 0 to 1.
    float m_ground = 0.0f;            ///< Height of the ground below it, smoothed.
    float m_tilt   = 0.0f;            ///< Radians it goes uphill, smoothed.
    float m_look   = 0.0f;            ///< Radians its head is turned to the left.
    std::array<float, 2> m_twitch{};  ///< Of each ear, from 1 down to 0.

    std::array<Joint, PART_COUNT> m_joints;
};
