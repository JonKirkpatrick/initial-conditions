#include "scenes/FiresAndFireflies.h"
#include "core/Assets.h"
#include "environment/Land.h"
#include "renderer/LightingPass.h"
#include "scenes/Animals.h"
#include "scenes/Characters.h"
#include "scenes/PlacedProps.h"
#include "scenes/Vehicles.h"

#include <algorithm>
#include <optional>

FiresAndFireflies::FiresAndFireflies(const Surroundings& surroundings)
    : m_world(surroundings), m_kind(loadCampfireKind("./campfire.json")), m_fireflies(loadFirefliesKind("./fireflies.json"))
{
}

void FiresAndFireflies::findFires()
{
    const Model* model = Assets::Instance().getModel("Campfire");
    if (model == nullptr) return;
    for (const PlacedProps::PropGroup& group : m_world.props.groups())
    {
        if (group.model != model) continue;
        for (std::size_t i = m_fires.size(); i < group.placed.size(); ++i)
        {
            const glm::vec4& place = group.placed[i].positionAndScale;
            m_fires.emplace_back(glm::vec3(place), place.w, static_cast<std::uint32_t>(i + 1));
        }
        return;
    }
}

void FiresAndFireflies::findBlockers()
{
    m_blockers.clear();
    if (m_lights.empty()) return;
    const PointLight& fire = m_lights.front();
    const auto add = [&](const glm::vec3& centre, float radius)
    {
        if (glm::distance(centre, fire.place) < 0.7f * fire.reach) m_blockers.push_back({ centre, radius });
    };
    for (const BallBody& body : m_world.characters.physics().bodies()) add(glm::vec3(body.position), body.radius);
    for (const Animals::Resident& resident : m_world.animals.all())
    {
        const Animals::Kind& kind = m_world.animals.kinds()[resident.kind];
        const float          high = kind.height();
        add(resident.animal->position() + glm::vec3(0.0f, 0.55f * high, 0.0f), 0.3f * high);
    }
    for (const Vehicles::ParkedVehicle& parked : m_world.vehicles.all())
    {
        const float high = parked.vehicle->build().height;
        add(parked.vehicle->position() + glm::vec3(0.0f, 0.5f * high, 0.0f), 0.45f * high);
    }
    std::ranges::sort(m_blockers, {}, [&](const LightBlocker& blocker) { return glm::distance(blocker.centre, fire.place); });
    if (m_blockers.size() > LightingPass::MOST_BLOCKERS) m_blockers.resize(LightingPass::MOST_BLOCKERS);
}

void FiresAndFireflies::update(float dt, const View& view)
{
    m_time += dt;
    findFires();
    m_lights.clear();
    m_shining.clear();

    // Further away, a fire is only a few pixels
    constexpr float SEEN = 1500.0f, SHOWS_FLAMES = 600.0f; // Metres
    std::vector<const Campfire*> near;
    for (const Campfire& fire : m_fires)
        if (glm::distance(fire.ground(), view.camera) < SEEN) near.push_back(&fire);
    std::ranges::sort(near, {}, [&](const Campfire* fire) { return glm::distance(fire->ground(), view.camera); });
    if (near.size() > LightingPass::MOST_LIGHTS) near.resize(LightingPass::MOST_LIGHTS);
    for (const Campfire* fire : near)
    {
        // The eye is used to more light by day
        constexpr float BY_DAY = 0.18f;
        m_lights.push_back(fire->light(m_kind, m_time));
        m_lights.back().colour *= glm::mix(1.0f, BY_DAY, view.daylight);
        if (!view.isUnderwater && glm::distance(fire->ground(), view.camera) < SHOWS_FLAMES) fire->glow(m_kind, m_time, view.wind, m_shining);
    }
    findBlockers();

    const Land& land = m_world.land;
    m_fireflies.update(dt, { view.player.x, view.player.z }, view.daylight, glm::length(view.wind),
        { .heightAt = [&](float x, float z) { return std::max(land.groundAt(x, z), land.stillWaterAt(x, z)); },
          .suits = [&](float x, float z) -> std::optional<float>
          {
              if (!land.isLoaded(x, z)) return std::nullopt;
              if (land.heightAt(x, z) < land.stillWaterAt(x, z) || std::min(land.toRoad(x, z), land.toRibbon(x, z)) < 1.0f) return 0.0f;
              const auto&        places = m_fireflies.kind().places;
              const std::uint8_t cover  = land.coverAt(x, z);
              return places[cover < places.size() ? cover : 0];
          } });
    if (!view.isUnderwater) m_fireflies.glow(m_shining);

    const bool hears = !near.empty() && !view.isUnderwater;
    m_sound.update(dt, near.empty() ? glm::vec3(0.0f) : near.front()->ground() - view.camera, view.facing, hears ? m_kind.crackle : 0.0f);
}
