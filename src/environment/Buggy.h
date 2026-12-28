/**
 * @file Buggy.h
 * @brief A dune buggy on four sprung wheels.
 */

#pragma once
#include "environment/Vehicle.h"
#include <array>

class Model;

/**
 * @brief A solid body carried by the springs of its wheels, and moved by nothing but the grip of their tyres.
 *
 * Forces are per kilogram of the buggy, so they are accelerations.
 */
class Buggy : public Vehicle {
public:
    /// The separate parts of the model, in the order FL, FR, RL, RR.
    struct Frame {
        std::array<glm::vec3, 4> arms, wheels, shocks, rods;
        std::array<glm::vec3, 2> knuckles; ///< The front wheels steer about these.
        glm::vec3 steeringWheel, column;   ///< Its hub, and a point further along its axle.
        glm::vec3 seat;

        static Frame of(const Model& model);
    };

    /// Metres, seconds and radians.
    struct Settings {
        float topSpeed   = 21.0f;
        float push       = 7.5f;  ///< Gain in speed per second, from standing.
        float backwards  = 6.0f;  ///< Top speed in reverse.
        float brakes     = 14.0f;
        float gravity    = 12.0f;
        float frontGrip  = 1.15f; ///< Largest share of the load that the tyres turn into force.
        float rearGrip   = 0.88f; ///< Less than in front, so the back is the first to slide.
        float locked     = 0.45f; ///< Share of the grip to the side that is left with the handbrake on.
        float steering   = 0.56f;
        float stiffness  = 34.0f; ///< Of each spring, per metre.
        float damping    = 2.3f;
        float deepest    = 0.7f;  ///< Of the water it drives into.
    };

    Buggy(const Frame& frame, const glm::vec3& place, glm::vec2 heading, const World& world);

    void update(const Wish& wish, const World& world, float dt) override;

    glm::vec3  position()  const override;
    glm::vec3  velocity()  const override { return m_velocity; }
    glm::vec2  heading()   const override;
    bool       isInAir()   const override { return m_sinceGround > 0.15f; }
    bool       isResting() const override { return m_isResting; }
    Joint      body()      const override;
    PlacedPart part(std::string_view name) const override;
    void       bump(const glm::vec3& shift, const glm::vec3& change) override;
    Voice      voice()     const override { return m_voice; }

    float slip() const { return m_slip; } ///< Radians between where it points and where it goes.

    Settings settings;

private:
    struct Wheel {
        float squeeze = 0.0f; ///< Metres its spring is pushed in.
        float shown   = 0.0f; ///< The same, smoothed for drawing.
        float turned  = 0.0f; ///< Radians it has rolled ahead.
        float rolling = 0.0f; ///< Radians per second.
        bool  isDown  = false;
    };

    void getUp(const World& world, float dt);
    void steer(const Wish& wish, float dt);
    void step(const Wish& wish, const World& world, float dt);
    void keepOut(const World& world, const glm::dvec3& before, float yawBefore, float dt);
    void sound(const Wish& wish, float dt);
    float ahead() const; ///< Metres per second straight ahead.

    Frame      m_frame;
    glm::dvec3 m_centre;                 ///< Of its mass, in the world.
    glm::quat  m_turned;
    glm::vec3  m_velocity{ 0.0f };
    glm::vec3  m_spin{ 0.0f };           ///< World, radians per second.
    std::array<Wheel, 4> m_wheels;
    float m_steering    = 0.0f;          ///< Radians to the right.
    float m_slip        = 0.0f;
    float m_sinceGround = 0.0f;
    float m_still       = 0.0f;          ///< Seconds it has hardly moved.
    float m_fallen      = 0.0f;          ///< Seconds it has lain on its side or its back.
    bool  m_getsUp      = false;         ///< Rolls back onto its wheels.
    bool  m_isResting   = false;
    Voice m_voice;
};
