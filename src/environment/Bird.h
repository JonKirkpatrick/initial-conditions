/**
 * @file Bird.h
 * @brief An animal that walks on two legs and flies: cranes, eagles and puffins.
 */

#pragma once
#include "environment/Animal.h"
#include <array>

class Model;

/**
 * @brief Walks one bird about, flies it from place to place, and works out where all of its parts are.
 *
 * It flies away from whatever scares it, and now and then because it feels like it.
 */
class Bird : public Animal {
public:
    /// The separate parts of the model. Those in pairs have the left one first. The fans are the feathers beyond the wrist, FanC the outermost.
    enum Part { Body, NeckLow, NeckTop, Head, Tail, WingL, WingR, FanAL, FanAR, FanBL, FanBR, FanCL, FanCR,
                ShinL, ShinR, ShankL, ShankR, ToesL, ToesR, PART_COUNT };
    static constexpr std::array<const char*, PART_COUNT> PART_NAMES{
        "Body", "NeckLow", "NeckTop", "Head", "Tail", "WingL", "WingR", "FanAL", "FanAR", "FanBL", "FanBR", "FanCL", "FanCR",
        "ShinL", "ShinR", "ShankL", "ShankR", "ToesL", "ToesR" };

    /// Where things are in the model. It faces -Z with wings and neck stretched out, and its legs straight down to the ground.
    struct Frame {
        std::array<glm::vec3, PART_COUNT> joints{}; ///< What each part turns about.
        glm::vec3 eye{ 0.0f }; ///< Middle of the right eye.
        glm::vec3 toe{ 0.0f }; ///< Where the right foot touches the ground.

        static Frame of(const Model& model);
    };

    /// Metres, seconds and radians.
    struct Settings {
        float walkSpeed = 0.8f;
        float walkTime  = 1.2f;   ///< For both feet to take a step.
        float turnSpeed = 1.8f;   ///< On foot.
        float flySpeed  = 9.0f;
        float climbs    = 3.0f;   ///< Metres per second.
        float cruises   = 13.0f;  ///< Height above the land.
        float flapTime  = 0.45f;
        float flaps     = 0.65f;  ///< How far its wings go up and down.
        float glides    = 0.2f;   ///< Share of the time, 0 to 1.
        float stays     = 60.0f;  ///< Seconds on the ground before it feels like flying.
        float soars     = 0.0f;   ///< Seconds it circles before it lands again.
        float circles   = 26.0f;  ///< Radius of that.
        float upright   = 0.1f;   ///< How far its chest is up when it stands.
        float neckUp    = 0.85f;  ///< How far the neck is stretched when it stands, 0 to 1.
        float bows      = 0.35f;  ///< The body turns down to reach the ground with its beak.
        float headDown  = 1.1f;   ///< The slope of its face then.
        float bobs      = 0.0f;   ///< The head stays behind and catches up at each step, 0 to 1.
        float waddles   = 0.0f;   ///< The body rolls at each step.
        float folded    = 0.7f;   ///< Size of the feathers beyond the wrist when the wing is closed.
        float drops     = 0.17f;  ///< The shoulder goes down when the wing closes.
        bool  tucks     = false;  ///< Flies with its feet under the tail. Otherwise the legs trail behind.
        float radius    = 0.4f;   ///< Of the room it needs around its middle.
        float height    = 1.4f;
    };

    enum class Flight { Grounded, Leaping, Cruising, Landing };

    /// @param seed Every animal should have another, or they all do the same.
    Bird(const Frame& frame, const Settings& settings, const Habits& habits, glm::vec2 place, glm::vec2 heading,
         std::uint32_t seed, const World& world);

    void update(const World& world, float dt) override;

    /// Makes it fly, first in circles if its kind does, and then to a place to land.
    void takeOff() { m_stays = 0.0f; if (m_flight == Flight::Grounded) leap(); }

    std::span<const Joint> joints() const override { return m_joints; }
    const Joint& head()             const override { return m_joints[Head]; }
    float     radius() const override { return settings.radius; }
    float     height() const override { return settings.height; }
    float     speed()  const { return m_speed; }
    Flight    flight() const { return m_flight; }
    bool      isAirborne() const { return m_flight == Flight::Cruising || m_flight == Flight::Landing; }
    /// Where it stands, or is about to.
    glm::vec2 spot()   const { return m_flight == Flight::Grounded ? glm::vec2(m_position.x, m_position.z) : m_spot; }

    Settings settings;

private:
    struct Leg {
        glm::vec3 place{ 0.0f };  ///< Where it touches the ground, or would.
        glm::vec3 from{ 0.0f };   ///< Where it was lifted.
        bool      isDown = true;
        float     swung  = 0.0f;  ///< Share of the way.
        float     lift   = 0.0f;  ///< Metres it is raised halfway through the step.
        float     since  = 0.0f;  ///< Share of the stride since it should have come down.
        float     slope  = 0.0f;  ///< Radians the toes point up.
        glm::vec3 hangs{ 0.0f };  ///< Where it is in flight, from the bird's feet, facing north.
    };

    void advance(const World& world, float dt);
    void walk(const World& world, float dt);
    void step(const World& world, float dt);
    void pose(const World& world, float dt);

    void leap();
    void cruise(const World& world, float dt);
    void land(const World& world, float dt);
    void touchDown(const World& world);
    bool chooseSpot(const World& world); ///< False if there is nowhere to go.
    bool isSpot(glm::vec2 place, const World& world) const;
    bool startLanding(const World& world);
    bool isThreatNear(const glm::vec3& place, float distance, const World& world) const;
    glm::vec3 glideAt(float share) const; ///< On its way down.
    glm::vec3 rest(int leg) const;
    float     hipHeight() const;          ///< Of the knees, which hardly show, when it stands.

    Frame m_frame;
    float m_speed = 0.0f;
    float m_phase = 0.0f;         ///< Of the stride, 0 to 1. The left foot comes down at 0.
    std::array<Leg, 2> m_legs;

    // Flying
    Flight    m_flight = Flight::Grounded;
    float     m_since  = 0.0f;    ///< Seconds in this part of the flight.
    float     m_stays  = 0.0f;    ///< Seconds until it feels like flying.
    float     m_soars  = 0.0f;    ///< Seconds it goes on circling.
    float     m_side   = 1.0f;    ///< Of the circle: 1 counter-clockwise.
    glm::vec2 m_middle{ 0.0f };   ///< Of the circle.
    glm::vec2 m_spot{ 0.0f };     ///< Where it will land.
    bool      m_hasSpot  = false;
    bool      m_wasScared = false;
    bool      m_goesOn   = false; ///< Too close to turn to its spot, so it flies on and comes back.
    float     m_rise   = 0.0f;    ///< Metres per second.
    float     m_spin   = 0.0f;    ///< Radians per second.
    float     m_takes  = 1.0f;    ///< Seconds to land.
    glm::vec3 m_glideFrom{ 0.0f }, m_glideTo{ 0.0f }, m_glideStart{ 0.0f }, m_glideEnd{ 0.0f }; ///< Places and speeds.

    // For the pose
    float m_open   = 0.0f;        ///< Of the wings, 0 to 1.
    float m_effort = 0.0f;        ///< Of the wing beats, 0 to 1.
    float m_beat   = 0.0f;        ///< Of the wing beat, 0 to 1.
    float m_air    = 0.0f;        ///< 0 standing, 1 flying.
    float m_flare  = 0.0f;        ///< Braking with its wings, 0 to 1.
    float m_bounce = 0.0f;        ///< How much its body goes up and down with its wings.
    float m_pitch  = 0.0f;        ///< Radians its nose is up in flight.
    float m_bank   = 0.0f;        ///< Radians it leans to the left.
    float m_crouch = 0.0f;        ///< 0 to 1.
    float m_grazes = 0.0f;        ///< 0 to 1.
    float m_alert  = 0.0f;        ///< 0 to 1.
    float m_ground = 0.0f;        ///< Height of what is below its feet, smoothed.
    float m_drop   = 0.0f;        ///< Metres the body is lower, so that its legs can reach.
    float m_look   = 0.0f;        ///< Radians its head is turned to the left.

    std::array<Joint, PART_COUNT> m_joints;
};
