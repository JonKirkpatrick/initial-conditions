#include "scenes/RoadBridges.h"

#include "core/Assets.h"
#include "environment/CollisionWorld.h"
#include "environment/Land.h"
#include "environment/PlantGrowth.h"
#include "renderer/Frustum.h"

#include <algorithm>
#include <iostream>
#include <numeric>

namespace {

constexpr float AROUND = 45.0f; // Metres past a bridge that a ramp may reach
constexpr float BETWEEN = PlantGrowth::TREE_CELL + 2.0f * PlantGrowth::LOOKS_AROUND; // The corners that WildPlants asks about are this far apart

} // namespace

RoadBridges::RoadBridges(Land& land, CollisionWorld& collision, std::vector<RoadBridgeLine> lines)
    : m_land(land), m_collision(collision), m_lines(std::move(lines)), m_waiting(m_lines.size())
{
    if (m_lines.empty()) return;
    std::iota(m_waiting.begin(), m_waiting.end(), std::size_t{ 0 });
    for (const RoadBridgeLine& line : m_lines)
    {
        glm::vec2 low(line.points.front().x, line.points.front().z), high = low;
        for (const glm::vec3& point : line.points) low = glm::min(low, { point.x, point.z }), high = glm::max(high, { point.x, point.z });
        m_reach.emplace_back(low - AROUND - BETWEEN, high + AROUND + BETWEEN);
    }

    const auto material = [&](RoadBridge::Surface surface, const char* name, glm::vec3 colour, float roughness, float metallic)
    {
        MaterialData data{};
        data.albedoTint = glm::vec4(colour, 1.0f);
        data.roughness  = roughness;
        data.metallic   = metallic;
        const int index = Assets::Instance().useMaterial(name, data);
        if (index < 0) std::cerr << "Road bridges: the material table is full" << std::endl;
        m_materials[surface] = static_cast<std::uint32_t>(std::max(index, 0));
    };
    material(RoadBridge::Asphalt,    "RoadBridgeAsphalt",  { 0.25f, 0.25f, 0.26f }, 0.95f, 0.0f); // As the roads on the land
    material(RoadBridge::Concrete,   "RoadBridgeConcrete", { 0.66f, 0.65f, 0.61f }, 0.9f,  0.0f);
    material(RoadBridge::Girder,     "RoadBridgeGirder",   { 0.36f, 0.42f, 0.40f }, 0.6f,  0.2f);
    material(RoadBridge::Rail,       "RoadBridgeRail",     { 0.55f, 0.57f, 0.58f }, 0.5f,  0.5f);
    material(RoadBridge::Planks,     "RoadBridgePlanks",   { 0.55f, 0.48f, 0.39f }, 0.9f,  0.0f);
    material(RoadBridge::DarkPlanks, "RoadBridgePlanks2",  { 0.49f, 0.43f, 0.35f }, 0.9f,  0.0f);
    material(RoadBridge::Wood,       "RoadBridgeWood",     { 0.46f, 0.38f, 0.29f }, 0.9f,  0.0f);
}

void RoadBridges::placeWaiting()
{
    // At the start all of them, before anything grows. Later a few per frame
    constexpr std::size_t AT_ONCE = 4;
    std::size_t left = m_built.empty() ? m_waiting.size() : AT_ONCE;
    std::erase_if(m_waiting, [&](std::size_t index)
    {
        if (left == 0) return false;
        for (const glm::vec3& point : m_lines[index].points)
            for (const glm::vec2 off : { glm::vec2(-AROUND), glm::vec2(AROUND, -AROUND), glm::vec2(AROUND), glm::vec2(-AROUND, AROUND) })
                if (!m_land.isLoaded(point.x + off.x, point.z + off.y)) return false;
        build(index);
        --left;
        return true;
    });
}

bool RoadBridges::isWaitingAt(float x, float z) const
{
    return std::ranges::any_of(m_waiting, [&](std::size_t index)
    {
        const glm::vec4& reach = m_reach[index];
        return x > reach.x && z > reach.y && x < reach.z && z < reach.w;
    });
}

void RoadBridges::build(std::size_t index)
{
    const RoadBridge bridge(m_lines, index, { .height = [this](float x, float z) { return m_land.heightAt(x, z); },
                                              .toRoad = [this](float x, float z) { return m_land.toRoad(x, z); } });
    RoadBridge::Mesh mesh = bridge.mesh();
    for (ModelVertex& vertex : mesh.vertices) vertex.material = m_materials[vertex.material];

    Built built{ std::make_unique<Model>(), nullptr, bridge.lowest(), bridge.highest() };
    built.model->build(mesh.vertices, mesh.indices);
    built.batch = std::make_unique<ModelBatch>(*built.model);
    built.batch->setInstances({ ModelInstance::make(mesh.origin, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f) });
    m_built.push_back(std::move(built));

    for (const RoadBridge::Solid& solid : bridge.solids()) m_collision.addProp(solid.shape, solid.place);
    m_land.addBridge(bridge);
}

void RoadBridges::draw(const glm::mat4& viewProj, const glm::vec3& camera, float range) const
{
    const Frustum frustum(viewProj);
    for (const Built& bridge : m_built)
    {
        const glm::vec3 low = bridge.lowest - camera, high = bridge.highest - camera;
        if (glm::length(glm::max(glm::max(low, -high), glm::vec3(0.0f))) > range || !frustum.mayContain(low, high)) continue;
        bridge.batch->draw();
    }
}
