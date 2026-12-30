/**
 * @file Hare.h
 * @brief A hare that sits, grazes, hops about, and runs from whoever comes too close.
 */

#pragma once
#include <array>
#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <random>

class Model;

/**
 * @brief Decides what one hare does, moves it, and works out where all of its parts are.
 *
 * A foot that is down stays where it is until it is lifted, and the legs bend to suit.
 */
class Hare {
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

    /// Where a part is now.
    struct Joint {
        glm::vec3 position{ 0.0f };
        glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    };

    /// Metres and seconds.
    struct Settings {
        float stride     = 1.05f; ///< Length of a hop when nothing is the matter.
        float hopTime    = 0.62f;
        float fleeStride = 2.3f;
        float fleeTime   = 0.44f;
        float notices    = 13.0f; ///< Distance at which it stops grazing and watches.
        float scares     = 6.0f;  ///< Distance at which it runs.
        float safe       = 24.0f; ///< Distance at which it stops running.
        float roams      = 18.0f; ///< How far it goes from its home.
    };

    /// What it moves on, and what it is afraid of.
    struct World {
        std::function<float(float x, float z)> height;
        /// Moves a circle of RADIUS over the ground from one place towards another, and returns where it gets to.
        std::function<glm::vec2(glm::vec2 from, glm::vec2 to, float dt)> slide;
        float seaLevel = -1.0e9f;
        std::optional<glm::vec3> threat; ///< Feet of the player.
    };

    enum class Doing { Sitting, Grazing, Watching, Hopping, Fleeing };

    static constexpr float RADIUS = 0.35f; ///< Metres of room it needs around its centre.
    static constexpr float HEIGHT = 1.0f;  ///< Metres, without most of its ears.

    /// @param seed Every hare should have another, or they all do the same.
    Hare(const Frame& frame, glm::vec2 place, glm::vec2 heading, std::uint32_t seed, const World& world);

    void update(const World& world, float dt);

    /// Sends it somewhere. It gives up if it can't get there, or if it is frightened on the way.
    void goTo(glm::vec2 place);

    const glm::vec3& position() const { return m_position; } ///< On the ground below it.
    glm::vec2        heading()  const;
    Doing            doing()    const { return m_doing; }
    bool             isHopping() const { return m_hops; }
    const std::array<Joint, PART_COUNT>& joints() const { return m_joints; }

    /// World position of a point given in the model, on its head.
    glm::vec3 onHead(const glm::vec3& point) const;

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

    void think(const World& world, float dt);
    void wander(const World& world);
    bool isGood(glm::vec2 place, const World& world) const;
    void advance(const World& world, float dt);
    void hop(const World& world, float dt);
    void sit(const World& world, float dt);
    void pose(const World& world, float dt);

    float stanceOf(bool hind) const;  ///< Metres it goes on over a paw that is down.
    float landsAt(int paw) const;     ///< Share of the hop at which a paw comes down.
    float landsAhead(bool hind) const; ///< Metres in front of the middle where it does.
    float beginsAt() const;           ///< Share of the hop in which it is like sitting.
    glm::vec2 restingPlace(int paw) const;
    float random(float low, float high);

    Frame        m_frame;
    std::mt19937 m_rng;
    glm::vec3    m_position;
    float        m_yaw;               ///< Radians, counter-clockwise from north.
    glm::vec2    m_home;              ///< World X and Z it stays around.

    Doing     m_doing = Doing::Sitting;
    float     m_wait  = 0.0f;         ///< Seconds until it thinks of something else.
    glm::vec2 m_goal{ 0.0f };
    float     m_tries = 0.0f;         ///< Seconds it has been on its way there.
    float     m_wantedYaw = 0.0f;
    float     m_dodge     = 0.0f;     ///< Radians off the straight way while it flees.
    float     m_dodgeTime = 0.0f;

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
    float m_age    = 0.0f;            ///< Seconds.
    std::array<float, 2> m_twitch{};  ///< Of each ear, from 1 down to 0.

    std::array<Joint, PART_COUNT> m_joints;
};
