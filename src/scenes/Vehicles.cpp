#include "scenes/Vehicles.h"
#include "audio/SeaSounds.h"
#include "core/Assets.h"
#include "core/ToGlm.h"
#include "ecs/EntityManager.hpp"
#include "environment/CollisionWorld.h"
#include "environment/Heading.h"
#include "environment/Land.h"
#include "environment/OrbPhysics.h"
#include "renderer/Splashes.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/quaternion.hpp>
#include <iostream>
#include <utility>

Vehicles::Vehicles(const Surroundings& surroundings, std::vector<VehiclePlacement> waiting, std::function<std::optional<Driver>()> driver)
    : m_entityManager(surroundings.entities), m_player(surroundings.player), m_camera(surroundings.camera), m_land(surroundings.land)
    , m_collision(surroundings.collision), m_orbPhysics(surroundings.orbPhysics), m_splashes(surroundings.splashes)
    , m_seaSounds(surroundings.seaSounds), m_driver(std::move(driver)), m_waitingVehicles(std::move(waiting))
{
}

bool Vehicles::addVehicle(const std::string& kind, glm::vec2 place, glm::vec2 heading)
{
    const Model* model = Assets::Instance().getModel(kind);
    if (model == nullptr) return false;

    const Vehicle::World world{
        .height = [this](float x, float z) { return m_land.heightAt(x, z); },
        .normal = [this](float x, float z) { return toGLMVec3(m_land.normalAt(x, z)); },
        .slide  = {},
        .seaLevel = m_land.stillWaterAt(place.x, place.y),
        .sea    = [this](float x, float z) { const auto sea = m_land.seaAt(x, z); return Vehicle::Sea{ sea.height, sea.velocity }; } };
    const auto make = [&](glm::vec2 at) -> std::unique_ptr<Vehicle>
    {
        const glm::vec3 spot(at.x, 0.0f, at.y);
        if (kind == "Watercraft") return std::make_unique<Watercraft>(Watercraft::Frame::of(*model), spot, heading, world);
        if (kind == "Biplane") return std::make_unique<Biplane>(Biplane::Frame::of(*model), spot, heading, world);
        if (kind == "Buggy") return std::make_unique<Buggy>(Buggy::Frame::of(*model), spot, heading, world);
        return std::make_unique<Walker>(Walker::Frame::of(*model), spot, heading, world);
    };

    // Rings around the place it should go to, until there is room
    const Vehicle::Build build = make(place)->build();
    const glm::vec2 reach = build.reach;
    constexpr float WINGS = 3.2f;
    const float     room  = build.flies ? WINGS : std::max(reach.x, reach.y) + 0.4f; // Metres
    constexpr float FURTHEST = 60.0f, SPACING = 1.5f;
    constexpr float LEVEL = 0.95f, DRY = 0.6f;                 // Height of the normal, metres above the sea
    const auto isClear = [&](glm::vec2 at)
    {
        const float ground = m_land.heightAt(at.x, at.y), water = m_land.stillWaterAt(at.x, at.y);
        constexpr float SHALLOW = 0.6f, DEEP = 1.1f; // Metres of water, so that one can wade to it
        if (build.floats ? ground > water - SHALLOW || ground < water - DEEP
                         : ground < water + DRY || m_land.normalAt(at.x, at.y).y < LEVEL) return false;
        bool blocked = false;
        m_collision.forEachPropContact({ at.x, ground + 0.8f, at.y }, room, [&](const glm::vec3&, float, float) { blocked = true; });
        return !blocked;
    };
    bool found = isClear(place);
    glm::vec2 spot = place;
    for (float distance = SPACING; !found && distance <= FURTHEST; distance += SPACING)
    {
        const int count = static_cast<int>(glm::two_pi<float>() * distance / SPACING);
        for (int i = 0; i < count && !found; ++i)
        {
            const float angle = glm::two_pi<float>() * static_cast<float>(i) / static_cast<float>(count);
            spot  = place + distance * glm::vec2(std::cos(angle), std::sin(angle));
            found = isClear(spot);
        }
    }
    if (!found) return false;

    ParkedVehicle parked;
    parked.vehicle = make(spot);
    parked.model   = model;
    parked.parts   = std::make_unique<ModelParts>(*model);
    const ModelInstance away = ModelInstance::make({ spot.x, -10000.0f, spot.y }, Heading::facing(heading), 1.0f);
    for (const ModelCollider& shape : model->colliders()) parked.shapes.push_back(m_collision.addProp(shape, away));
    m_vehicles.push_back(std::move(parked));
    updateVehicles(0.0f);
    return true;
}

void Vehicles::placeWaitingVehicles(glm::vec2 home)
{
    if (m_waitingVehicles.empty()) return;
    std::erase_if(m_waitingVehicles, [&](const VehiclePlacement& placement)
    {
        const glm::vec2 place = home + placement.offset;
        if (!m_land.isLoaded(place.x, place.y)) return false;

        const float yaw = glm::radians(placement.yaw);
        if (!addVehicle(placement.kind, place, { -std::sin(yaw), -std::cos(yaw) }))
            std::cerr << "There is no room for a " << placement.kind << " near " << place.x << ", " << place.y << std::endl;
        return true;
    });
}

void Vehicles::updateVehicles(float dt)
{
    const std::optional<Driver> driver = m_driver();
    for (int i = 0; i < static_cast<int>(m_vehicles.size()); ++i)
    {
        ParkedVehicle& parked   = m_vehicles[i];
        Vehicle&       vehicle  = *parked.vehicle;
        const bool     isRidden = driver && i == driver->index;
        const Vehicle::Build& build = vehicle.build();
        const bool isAfloat = vehicle.isAfloat();
        if (!isRidden && parked.isSolid && !isAfloat) continue;
        if (!isRidden && isAfloat)
        {
            // Bobs up and down as long as someone could see it. Further away the land may not even be loaded
            constexpr float SEEN = 250.0f; // Metres
            const auto& player = m_entityManager.getTransform(m_player).pos;
            if (!parked.places.empty() && glm::distance(glm::vec2(player.x, player.z), Heading::flat(vehicle.position())) > SEEN) continue;
        }

        const auto standAt = [&](const glm::vec3& place)
        {
            const ModelInstance stands = ModelInstance::make(place, Heading::facing(vehicle.heading()), 1.0f);
            for (std::size_t s = 0; s < parked.shapes.size(); ++s)
                m_collision.moveProp(parked.shapes[s], parked.model->colliders()[s], stands, 0.0f);
        };
        if (isRidden && parked.isSolid)
        {
            // The driver steers around things now, and this must not be one of them
            standAt(vehicle.position() - glm::vec3(0.0f, 10000.0f, 0.0f));
            parked.isSolid = false;
        }

        Vehicle::Wish wish;
        wish.facing = vehicle.heading();
        wish.stop   = true;
        if (isRidden) wish = driver->wish;

        const Vehicle::World world{
            .height = [&](float x, float z) { return m_land.floorAt(x, vehicle.position().y, z); },
            .normal = [&](float x, float z) { return m_land.floorNormalAt(x, vehicle.position().y, z); },
            .slide  = [&](glm::vec2 from, glm::vec2 to, float step, glm::vec3& velocity)
            {
                const float feet = vehicle.position().y;
                const CollisionWorld::Body body{ .radius = build.radius, .feet = feet + 0.1f, .head = feet + build.height + 0.4f };
                const sf::Vector2f end = m_collision.slide({ from.x, from.y }, { to.x, to.y }, step, body, velocity);
                return glm::vec2(end.x, end.y);
            },
            .seaLevel = m_land.stillWaterAt(vehicle.position().x, vehicle.position().z),
            .sea = [this](float x, float z) { const auto sea = m_land.seaAt(x, z); return Vehicle::Sea{ sea.height, sea.velocity }; } };
        if (dt > 0.0f)
        {
            const glm::vec2 before = vehicle.heading();
            vehicle.update(wish, world, dt);

            // Bumps into a bridge from below. With as much room as slide() keeps, or that would push it aside
            constexpr float ROOM = 0.45f, BOUNCE = 0.3f; // Metres, share of the speed
            const glm::vec3 at   = vehicle.position();
            const float     over = at.y + build.height + ROOM - m_land.ceilingAt(at);
            if (over > 0.0f && at.y - over > m_land.heightAt(at.x, at.z))
                vehicle.bump({ 0.0f, -over, 0.0f }, { 0.0f, -std::max(vehicle.velocity().y, 0.0f) * (1.0f + BOUNCE), 0.0f });
            if (build.shovesOrbs && (isRidden || !vehicle.isAfloat())) shoveOrbs(vehicle);
            if (isRidden) driver->moved(vehicle, Heading::angleTo(before, vehicle.heading()), dt);
        }
        if (isRidden) hearEngine(vehicle, driver->isIn);
        wetVehicle(vehicle, dt);

        if (!isRidden && vehicle.isResting())
        {
            standAt(vehicle.position());
            parked.isSolid = true;
        }

        // The vertices of every object are given from the origin of the whole model, but it turns about its joint
        parked.places.clear();
        for (const ModelNode& node : parked.model->nodes())
        {
            const auto [pivot, joint] = vehicle.part(node.name);
            parked.places.push_back(ModelInstance::make(joint.position - joint.rotation * pivot, joint.rotation, 1.0f));
        }
    }
}

bool Vehicles::isHighUp(const Vehicle& vehicle) const
{
    constexpr float HIGH = 2.5f; // Metres
    const glm::vec3 at = vehicle.position();
    return vehicle.isInAir() && at.y > std::max(m_land.floorAt(at.x, at.y, at.z), m_land.stillWaterAt(at.x, at.z)) + HIGH;
}

void Vehicles::shoveOrbs(Vehicle& vehicle)
{
    const glm::vec2 speed = Heading::flat(vehicle.velocity());
    const glm::vec2 ahead = vehicle.heading(), right(-ahead.y, ahead.x);
    const glm::vec3 at    = vehicle.position();
    const auto&     build = vehicle.build();
    constexpr float WEIGHT = 1.6f; // As that of an orb, which is its radius squared

    for (int i = 0; i < static_cast<int>(m_orbPhysics.bodies().size()); ++i)
    {
        OrbBody& orb = m_orbPhysics.bodies()[i];
        const glm::vec3 offset(orb.position - glm::dvec3(at));
        const float     radius = orb.radius;
        if (std::abs(offset.x) > radius + 2.0f || std::abs(offset.z) > radius + 2.0f
            || offset.y < -radius || offset.y > build.height + radius) continue;

        // From the nearest point of the box around it
        const glm::vec3 local(glm::dot(Heading::flat(offset), right), offset.y, glm::dot(Heading::flat(offset), ahead));
        const glm::vec3 nearest(std::clamp(local.x, -build.reach.x, build.reach.x), std::clamp(local.y, 0.2f, build.height * 0.7f),
                                std::clamp(local.z, -build.reach.y, build.reach.y));
        glm::vec3 out = local - nearest;
        float distance = glm::length(out);
        if (distance >= radius) continue;
        if (distance > 0.001f) out /= distance;
        else
        {
            // Its middle is inside: out by the nearer side
            const float side = build.reach.x - std::abs(local.x), end = build.reach.y - std::abs(local.z);
            out      = side < end ? glm::vec3(std::copysign(1.0f, local.x), 0.0f, 0.0f) : glm::vec3(0.0f, 0.0f, std::copysign(1.0f, local.z));
            distance = -std::min(side, end);
        }
        out.y = std::max(out.y, 0.0f); // Never into the ground
        const glm::vec2 level  = right * out.x + ahead * out.z;
        const glm::vec3 normal = glm::normalize(glm::vec3(level.x, out.y, level.y) + glm::vec3(0.0f, 1.0e-4f, 0.0f));

        const float share = orb.inverseMass / (orb.inverseMass + 1.0f / WEIGHT); // Of the light one
        const float depth = radius - distance;
        constexpr float SLACK = 0.02f, AT_ONCE = 0.25f; // Metres
        const float     leave = std::clamp(depth - SLACK, 0.0f, AT_ONCE);
        orb.position += glm::dvec3(normal * (leave * share));

        const float into = glm::dot(glm::vec3(speed.x, 0.0f, speed.y) - orb.velocity, normal);
        glm::vec3   change(0.0f);
        if (into > 0.0f)
        {
            constexpr float BOUNCE = 0.35f, LIFT = 0.25f, NOTICED = 1.0f; // Metres per second
            const float blow = (1.0f + BOUNCE) * into;
            m_orbPhysics.pushOff(i, normal * (blow * share) + glm::vec3(0.0f, LIFT * blow * share, 0.0f));
            change = -normal * (blow * (1.0f - share));
            if (into > NOTICED)
            {
                orb.startled = orb.shoved = true;
                orb.startledFrom = glm::dvec3(at);
            }
        }
        const glm::vec3 back = -normal * (leave * (1.0f - share));
        if (into > 0.0f || leave > 0.0f) vehicle.bump({ back.x, 0.0f, back.z }, { change.x, 0.0f, change.z });
    }
}

void Vehicles::hearEngine(const Vehicle& vehicle, bool isIn)
{
    const Vehicle::Voice voice = vehicle.voice();
    if (voice.volume <= 0.0f) return;
    sf::Sound& engine = Assets::Instance().getSound("Engine");
    constexpr float VOLUME = 32.0f, HOPPING = 0.3f;
    const float volume = AudioManager::Instance().sfx.isMuted() ? 0.0f : VOLUME * voice.volume * (isIn ? 1.0f : HOPPING);
    engine.setPitch(voice.pitch);
    engine.setVolume(volume);
    if (engine.getStatus() == sf::Sound::Status::Playing) return;
    engine.setLooping(true);
    engine.play();
}

void Vehicles::wetVehicle(const Vehicle& vehicle, float dt)
{
    for (const Vehicle::Step& step : vehicle.steps())
    {
        const float water = m_land.stillWaterAt(step.place.x, step.place.z), depth = water - step.place.y;
        if (depth > 0.03f)
        {
            m_splashes.splash(glm::dvec3(step.place.x, water, step.place.z), 0.3f, 1.0f + 2.5f * step.force);
            m_seaSounds.wade(step.isLeft, depth, 2.0f + 5.0f * step.force);
        }
        // The footsteps of a person, but lower
        constexpr float VOLUME = 70.0f, PITCH = 0.6f;
        sf::Sound& sound = Assets::Instance().getSound(step.isLeft ? "FootLeft" : "FootRight");
        sound.setPitch(PITCH);
        AudioManager::Instance().sfx.playSound(sound, VOLUME * step.force * std::clamp(1.0f - depth, 0.0f, 1.0f));
    }

    for (const Vehicle::Stir& stir : vehicle.stirs())
    {
        const auto& eye = m_entityManager.getTransform(m_camera).pos;
        if (glm::distance(glm::vec2(eye.x, eye.z), Heading::flat(stir.place)) > Splashes::REACH) continue;
        if (!stir.isSplash) m_splashes.stir(stir.place, stir.size, stir.speed);
        else
        {
            m_splashes.splash(stir.place, stir.size, stir.speed);
            m_seaSounds.splash(stir.place, stir.size, stir.speed);
        }
    }

    // Wheels throw up water all the time
    if (vehicle.build().turnsToLook || vehicle.build().floats) return;
    const glm::vec3 at    = vehicle.position();
    const float     speed = glm::length(vehicle.velocity()), water = m_land.stillWaterAt(at.x, at.z), depth = water - at.y;
    if (depth < 0.05f || speed < 1.0f) return;
    constexpr float SPACING = 0.7f; // Metres
    m_vehicleStirred += speed * dt;
    if (m_vehicleStirred < SPACING) return;
    m_vehicleStirred = 0.0f;
    m_splashesLeft   = !m_splashesLeft;
    const glm::vec2 ahead = vehicle.heading(), right(-ahead.y, ahead.x);
    const glm::vec2 wheel = Heading::flat(at) + ahead * 0.8f + right * (m_splashesLeft ? -0.75f : 0.75f);
    m_splashes.splash(glm::dvec3(wheel.x, water, wheel.y), 0.3f, std::min(1.0f + speed * 0.35f, 4.5f));
    m_seaSounds.wade(m_splashesLeft, depth, speed);
}

void Vehicles::draw() const
{
    for (const ParkedVehicle& parked : m_vehicles) parked.parts->draw(parked.places);
}

void Vehicles::drawGlass() const
{
    for (const ParkedVehicle& parked : m_vehicles) parked.parts->draw(parked.places, true);
}
