/**
 * @file Ride.h
 * @brief One character's way into a vehicle, through the world in it, and out again.
 */

#pragma once

#include "core/Bindings.h"
#include "ecs/SoAEntityManager.hpp"
#include "renderer/FollowCamera.h"
#include "scenes/PlayedCharacter.h"
#include "scenes/Vehicles.h"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <optional>
#include <SFML/System/Vector2.hpp>

class CollisionWorld;
class EntityManager;
class Land;
class Orbs;

/**
 * @brief Gets a played character in and out of vehicles, looks around from there, flies by hand, and shows the cockpit.
 *
 * On its own feet, it only passes on what PlayedCharacter does. Everything it is made from must outlive it.
 */
class Ride
{
public:
    /** @brief How far the character is with getting in or out. */
    enum class Riding { No, Entering, Seated, Stopping, Leaving };

    Ride(EntityManager& entities, const Land& land, const CollisionWorld& collision, Orbs& orbs, Vehicles& vehicles, PlayedCharacter& played,
         const SoAEntityHandle& player, const SoAEntityHandle& camera);

    Ride(const Ride&) = delete;
    Ride& operator=(const Ride&) = delete;

    /// Gets in or out of a vehicle. Returns `false` if there is nothing to get into.
    bool useVehicle();

    /**
     * @brief Turns the player's input into movement of their character, or of where it looks from its vehicle.
     * @param looked How far the view turns in this frame to the right and down, in pixels of the mouse.
     * @param feel How the player likes the view to answer.
     */
    void steerCharacter(sf::Vector2f looked, const Bindings::Feel& feel, float dt);

    /// What the character does with the vehicle it is in, or on its way in or out of.
    std::optional<Vehicles::Driver> driver();

    /// Moves the character along with its vehicle, or through the air on its way in or out.
    void carryRider(float dt);

    /** @brief Moves the player entity to where the character or its vehicle is. */
    void followCharacter();

    /** @brief What the camera has to know about the character and its vehicle. */
    FollowCamera::Subject characterSubject();

    /** @brief Points the camera at the character from behind. */
    void updateFollowCamera(float dt, const Camera::Lens& lens);

    /// Moves the camera into the cockpit, or back out. Call after updateFollowCamera().
    void updateCockpitCamera(float dt);

    /** @brief Where the character sits if they are in the way of the camera. */
    std::optional<glm::vec3> hiddenDriver() const;

    /** @brief The aeroplane the player sits in, or nullptr. */
    const Vehicle* flownVehicle() const;

    /// Whether an orb sits in a vehicle, or is on its way in or out.
    /// Where the character sits, and what it holds, unless it is on its own feet.
    std::optional<Figure::Seat> seat() const;

    bool isRider(SoAEntityHandle e) const { return m_riding != Riding::No && e == m_played.character(); }

    bool           isRiding() const { return m_riding != Riding::No; } ///< Also on its way in or out.
    bool           isSeated() const { return m_riding == Riding::Seated || m_riding == Riding::Stopping; }
    const Vehicle& vehicle()  const { return m_vehicles.at(m_ridden); } ///< Only while isRiding().

    glm::vec2 lookingTo() const { return m_lookingTo; } ///< World X and Z the driver looks in.
    float     lookingUp() const { return m_lookingUp; } ///< Radians.

    void switchView() { m_fromCockpit = !m_fromCockpit; } ///< Between the driver's eyes and the camera behind it.
    void flyByHand()  { m_fliesByHand = true; }           ///< Until the mouse is moved.

private:
    /// Turns the view of the driver along with a vehicle that is steered, by radians clockwise.
    void lookFromVehicle(const Vehicle& vehicle, float turned, float dt);

    /// A clear spot beside the ridden vehicle, as the centre of the character standing there.
    glm::vec3 spotBeside(const Vehicle& vehicle);

    /** @brief Whether the mouse or the controller flies it, and where the pilot looks besides that. */
    void steerFlight(const Bindings::Feel& feel, float dt);

    EntityManager&         m_entityManager;
    const Land&            m_land;
    const CollisionWorld&  m_collision;
    Orbs&                  m_orbs;
    Vehicles&              m_vehicles;
    PlayedCharacter&       m_played;
    const SoAEntityHandle& m_player;
    const SoAEntityHandle& m_camera;

    int       m_ridden        = -1;                   ///< In m_vehicles, unless m_riding is No.
    Riding    m_riding        = Riding::No;
    float     m_hopped        = 0.0f;                 ///< Share of the hop into or out of the seat.
    glm::vec3 m_hopEnd{ 0.0f };                       ///< Where the character hops from, or to when it leaves.
    glm::quat m_hopFacing{ 1.0f, 0.0f, 0.0f, 0.0f };  ///< How it faced there.
    glm::vec2 m_lookingTo{ 0.0f, -1.0f };             ///< World X and Z the driver looks in. A walker turns there.
    float     m_lookingUp     = 0.0f;                 ///< Radians.
    float     m_sinceLooked   = 0.0f;                 ///< Seconds since they last looked around with the mouse.
    bool      m_fliesByHand   = false;                ///< With the stick of the controller, not to where one looks.
    float     m_handView      = 0.0f;                 ///< 0 to 1: how much the view from the cockpit goes along with that.
    glm::vec2 m_glance{ 0.0f };                       ///< Radians to the right and up that the pilot looks away from the nose.
    float     m_sinceGlance   = 10.0f;                ///< Seconds.
    glm::vec2 m_flightHeading{ 0.0f, -1.0f };         ///< Where it flies, as the camera sees it: a loop does not turn it round.
    float     m_upsideDown    = 0.0f;                 ///< Seconds that it has been.
    float     m_cameraFlying  = 0.0f;                 ///< 0 to 1: how far the camera behind it looks along the flight.
    float     m_cameraUnder   = 0.0f;                 ///< 0 to 1: how far the camera behind it dives along.
    bool      m_fromCockpit   = true;                 ///< See through the driver's eyes, rather than from behind.
    glm::vec3 m_cockpitEye{ 0.0f };                   ///< Where the camera is in there.
    glm::quat m_cockpitView{ 1.0f, 0.0f, 0.0f, 0.0f };
    float     m_inCockpit     = 0.0f;                 ///< 0 = the camera is outside, 1 = in the cockpit.
};
