/**
 * @file Watercraft.h
 * @brief A small boat that can dive for a while.
 */

#pragma once
#include "environment/Vehicle.h"

class Model;

/**
 * @brief Floats on the waves, driven by a propeller and steered by a rudder.
 *
 * Its origin is on its waterline. Beaches lift it like the sea does, so it runs aground softly.
 */
class Watercraft : public Vehicle {
public:
    /// The separate parts of the model.
    struct Frame {
        glm::vec3 propeller, rudder, planes[2], yoke, column, canopy, seat;

        static Frame of(const Model& model);
    };

    /// Metres, seconds and radians.
    struct Settings {
        float topSpeed  = 13.0f;
        float topUnder  = 8.0f;  ///< Below the surface.
        float push      = 6.5f;  ///< Gain in speed per second, from standing.
        float backwards = 4.0f;  ///< Top speed in reverse.
        float gravity   = 12.0f;
        float deepest   = 3.0f;  ///< Of its waterline, where the sea has that much room.
        float air       = 20.0f; ///< It can stay below this long.
        float refill    = 5.0f;  ///< Seconds of air it takes in for every second at the surface.
        float leap      = 8.5f;  ///< Fastest that it comes up with its tanks blown.
        float turning   = 1.15f; ///< Per second.
    };

    Watercraft(const Frame& frame, const glm::vec3& place, glm::vec2 heading, const World& world);

    void update(const Wish& wish, const World& world, float dt) override;

    glm::vec3  position()  const override { return glm::vec3(m_position); }
    glm::vec3  velocity()  const override { return m_velocity; }
    glm::vec2  heading()   const override;
    bool       isInAir()   const override { return m_inAir > 0.12f; }
    bool       isResting() const override { return m_isMoored; }
    Joint      body()      const override;
    PlacedPart part(std::string_view name) const override;
    void       bump(const glm::vec3& shift, const glm::vec3& change) override;
    bool       canLeave()  const override;
    float      opening()   const override { return m_open; }
    Voice      voice()     const override { return m_voice; }
    float      depth()     const override { return m_depth; } ///< Of its waterline.

    float air() const { return m_air; } ///< Seconds that it can stay below.

    Settings settings;

private:
    void step(const Wish& wish, const World& world, float dt);
    void keepOut(const World& world, const glm::dvec3& before, float dt);
    void stirWater(const World& world, float dt);
    void sound(const Wish& wish, float dt);

    Frame      m_frame;
    glm::dvec3 m_position;
    glm::vec3  m_velocity{ 0.0f };
    float m_yaw = 0.0f, m_pitch = 0.0f, m_roll = 0.0f; ///< To the left, nose up and right side down.
    float m_yawing = 0.0f, m_pitching = 0.0f, m_rolling = 0.0f;
    float m_depth    = 0.0f;
    float m_air      = 20.0f;
    bool  m_isUnder  = false; ///< With its canopy as well.
    bool  m_isSpent  = false; ///< Out of air, and on its way up for more.
    bool  m_isBlown  = false; ///< Shoots up with empty tanks.
    bool  m_isAground = false;
    bool  m_isMoored = false;
    glm::dvec2 m_mooring{ 0.0 };
    float m_inAir    = 0.0f;  ///< Seconds.
    float m_falling  = 0.0f;  ///< Metres per second, before it came down.
    float m_stirred  = 0.0f;  ///< Metres since its last ring.
    bool  m_stirsLeft = false;
    float m_steering = 0.0f;  ///< -1 to 1, to the right.
    float m_planing  = 0.0f;  ///< Radians that its bow planes point down.
    float m_turned   = 0.0f;  ///< Of the propeller.
    float m_spinning = 0.0f;  ///< Radians per second.
    float m_open     = 0.0f;  ///< Of the canopy, 0 to 1.
    float m_time     = 0.0f;
    Voice m_voice;
};
