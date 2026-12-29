/**
 * @file Vehicles.h
 * @brief Everything in the world that a character can drive.
 */

#pragma once

#include "ecs/SoAEntityManager.hpp"
#include "environment/Biplane.h"
#include "environment/Buggy.h"
#include "environment/Vehicle.h"
#include "environment/Walker.h"
#include "environment/Watercraft.h"
#include "renderer/Model.h"

#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <memory>
#include <optional>
#include <string>
#include <vector>

class CollisionWorld;
class EntityManager;
class Land;
class OrbPhysics;
class SeaSounds;
class Splashes;

/**
 * @brief Places vehicles, moves them, makes them solid while they are parked, and draws them.
 *
 * Someone else says who drives. Must be destroyed while the window's OpenGL context is active.
 */
class Vehicles
{
public:
    /** @brief One vehicle in the world. */
    struct ParkedVehicle
    {
        std::unique_ptr<Vehicle>    vehicle;
        const Model*                model = nullptr;
        std::unique_ptr<ModelParts> parts; ///< Draws it.
        std::vector<std::uint32_t> shapes; ///< In the collision world, one per collider of its model.
        bool                       isSolid = false; ///< Those are where it stands. While it moves they are out of the way.
        std::vector<ModelInstance> places; ///< Of every object of the model, for drawing.
    };

    /** @brief Where a level wants a vehicle, until the land there has loaded. */
    struct VehiclePlacement
    {
        std::string kind; ///< "Walker", "Buggy", "Watercraft" or "Biplane", which are also the names of their models.
        glm::vec2 offset; ///< Metres east and south of the start.
        float     yaw;    ///< Degrees, counter-clockwise from north.
    };

    /** @brief Whoever is in a vehicle, or on their way in or out. */
    struct Driver
    {
        int           index; ///< Of the vehicle.
        Vehicle::Wish wish;
        bool          isIn;  ///< Sits in it.
        std::function<void(const Vehicle&, float turned, float dt)> moved; ///< Called once it has moved, and turned by some radians clockwise.
    };

    /** @brief What the vehicles are made for. All of it must outlive them. */
    struct Surroundings
    {
        EntityManager&         entities;
        const SoAEntityHandle& player; ///< Boats far away from them lie still.
        const SoAEntityHandle& camera; ///< Splashes far away from it are left out.
        const Land&            land;
        CollisionWorld&        collision;
        OrbPhysics&            orbPhysics;
        Splashes&              splashes;
        SeaSounds&             seaSounds;
    };

    /**
     * @param waiting Those to add once the land there has loaded.
     * @param driver Says who drives, if anyone does.
     */
    Vehicles(const Surroundings& surroundings, std::vector<VehiclePlacement> waiting, std::function<std::optional<Driver>()> driver);

    Vehicles(const Vehicles&) = delete;
    Vehicles& operator=(const Vehicles&) = delete;

    /// Puts a vehicle on clear, dry ground, or a boat on deep enough water, as near as possible to a place. Returns `false` if there is none.
    bool addVehicle(const std::string& kind, glm::vec2 place, glm::vec2 heading);

    /// Adds the vehicles of the level once the land has loaded. They stand around `home`.
    void placeWaitingVehicles(glm::vec2 home);

    /// Moves the vehicles.
    void updateVehicles(float dt);

    /// Draws every vehicle with the current program.
    void draw() const;

    /// Draws only their glass with the current program.
    void drawGlass() const;

    /// Whether it flies too high to get out of.
    bool isHighUp(const Vehicle& vehicle) const;

    const Vehicle& at(int index) const { return *m_vehicles[index].vehicle; }
    const std::vector<ParkedVehicle>& all() const { return m_vehicles; }

private:
    /// Knocks away the orbs that a vehicle runs into. The heavy ones also stop the vehicle.
    void shoveOrbs(Vehicle& vehicle);

    /// Plays the engine of the ridden vehicle, if it has one.
    void hearEngine(const Vehicle& vehicle, bool isIn);

    /// Splashes and footsteps of a vehicle.
    void wetVehicle(const Vehicle& vehicle, float dt);

    EntityManager&         m_entityManager;
    const SoAEntityHandle& m_player;
    const SoAEntityHandle& m_camera;
    const Land&            m_land;
    CollisionWorld&        m_collision;
    OrbPhysics&            m_orbPhysics;
    Splashes&              m_splashes;
    SeaSounds&             m_seaSounds;
    std::function<std::optional<Driver>()> m_driver;

    std::vector<VehiclePlacement> m_waitingVehicles;
    std::vector<ParkedVehicle>    m_vehicles;
    float     m_vehicleStirred = 0.0f;                ///< Metres it drove through the water since its last splash.
    bool      m_splashesLeft  = false;                ///< Which side that was on.
};
