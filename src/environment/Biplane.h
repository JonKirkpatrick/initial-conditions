/**
 * @file Biplane.h
 * @brief A small aeroplane that flies to where its pilot looks, or as they move the stick.
 */

#pragma once
#include "environment/Vehicle.h"

class Model;

/**
 * @brief Flies along its nose, held up by its wings as long as it is fast enough.
 *
 * It turns and tilts by simple rules, not by the forces on each wing, and its speed comes from the propeller,
 * the drag, and climbing and diving. Hitting something never breaks it.
 *
 * With a hand on the stick it turns about its own axes, so it can fly loops and upside down, and a bank pulls it round.
 */
class Biplane : public Vehicle {
public:
    /// The separate parts of the model.
    struct Frame {
        glm::vec3 propeller, rudder, elevator, ailerons[4], wheels[2], tailWheel, stick, seat; ///< Left before right, the top wing first.

        static Frame of(const Model& model);
    };

    /// Metres, seconds and radians.
    struct Settings {
        float topSpeed  = 30.0f; ///< Level, at full throttle.
        float push      = 7.0f;  ///< Gain in speed per second, from standing.
        float gravity   = 10.0f;
        float takeOff   = 13.0f; ///< Speed at which it leaves the ground.
        float stall     = 9.0f;  ///< Below this its wings begin to let go.
        float turning   = 0.85f; ///< Per second.
        float pitching  = 1.1f;
        float rolling   = 3.2f;  ///< With the keys.
        float bank      = 0.95f; ///< How far it leans into its turns.
        float looping   = 1.9f;  ///< With the stick pulled back all the way.
        float banking   = 0.95f; ///< How fast it turns on one wing.
        float ruddering = 0.55f;
        float brakes    = 9.0f;
        float ceiling   = 700.0f; ///< Above the sea.
        float paddling  = 3.0f;  ///< Speed on the water.
    };

    Biplane(const Frame& frame, const glm::vec3& place, glm::vec2 heading, const World& world);

    void update(const Wish& wish, const World& world, float dt) override;

    glm::vec3  position()  const override;
    glm::vec3  velocity()  const override { return m_velocity; }
    glm::vec2  heading()   const override;
    bool       isInAir()   const override { return m_sinceGround > 0.25f; }
    bool       isResting() const override;
    Joint      body()      const override;
    PlacedPart part(std::string_view name) const override;
    void       bump(const glm::vec3& shift, const glm::vec3& change) override;
    bool       canLeave()  const override;
    bool       isAfloat()  const override { return m_isAfloat; }
    float      steered()   const override { return m_steered; }
    Voice      voice()     const override { return m_voice; }

    float throttle() const { return m_throttle; } ///< 0 to 1.
    float roll()     const { return m_roll; }     ///< Radians, right side down.
    float pitch()    const { return m_pitch; }    ///< Radians, nose up.

    Settings settings;

private:
    void step(const Wish& wish, const World& world, float dt);
    void turn(const Wish& wish, float slope, float tilt, float dt);
    void turnByHand(const Wish& wish, float dt);
    void touchGround(const Wish& wish, const World& world, float dt);
    void touchWater(const Wish& wish, const World& world, float dt);
    void keepOut(const World& world, const glm::dvec3& before, float dt);
    void sound(const Wish& wish, float dt);
    glm::quat turned() const;
    glm::vec3 nose()   const { return turned() * glm::vec3(0.0f, 0.0f, -1.0f); }

    Frame      m_frame;
    glm::dvec3 m_centre;                  ///< Of its mass, in the world.
    glm::vec3  m_velocity{ 0.0f };
    float m_yaw = 0.0f, m_pitch = 0.0f, m_roll = 0.0f; ///< To the left, nose up and right side down.
    float m_yawing = 0.0f, m_pitching = 0.0f, m_rolling = 0.0f;
    float m_ruddering = 0.0f;             ///< To the right, by hand.
    float m_throttle    = 0.0f;
    float m_lift        = 0.0f;  ///< 0 to 1: how well its wings and rudders work at this speed.
    float m_steered     = 0.0f;
    float m_sinceGround = 0.0f;  ///< Seconds. Touching the water counts as well.
    float m_sinceRolled = 10.0f; ///< Seconds since a key rolled it.
    float m_shaken      = 0.0f;  ///< Seconds until it has recovered from hitting something.
    float m_still       = 0.0f;
    bool  m_isDown      = true;  ///< On its wheels.
    bool  m_isAfloat    = false;
    bool  m_isResting   = false;
    float m_stirred     = 0.0f;  ///< Metres since its last ring in the water.
    float m_turned      = 0.0f;  ///< Of the propeller.
    float m_rolled      = 0.0f;  ///< Of the wheels.
    float m_ailerons = 0.0f, m_elevator = 0.0f, m_rudder = 0.0f; ///< -1 to 1: to the right, nose up, to the right.
    Voice m_voice;
};
