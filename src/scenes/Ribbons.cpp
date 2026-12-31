#include "scenes/Ribbons.h"

#include "core/Assets.h"
#include "environment/CollisionWorld.h"
#include "environment/Land.h"
#include "renderer/Frustum.h"

#include <algorithm>
#include <iostream>

Ribbons::Ribbons(Land& land, CollisionWorld& collision, std::vector<RibbonLine> lines)
    : m_land(land), m_collision(collision)
{
    if (lines.empty()) return;
    m_land.setRibbons(RoadRibbons(std::move(lines)));
    m_waiting = m_land.ribbons().chunks();

    const auto material = [&](RoadRibbons::Surface surface, const char* name, glm::vec3 colour, float roughness)
    {
        MaterialData data{};
        data.albedoTint = glm::vec4(colour, 1.0f);
        data.roughness  = roughness;
        const int index = Assets::Instance().useMaterial(name, data);
        if (index < 0) std::cerr << "Ribbons: the material table is full" << std::endl;
        m_materials[surface] = static_cast<std::uint32_t>(std::max(index, 0));
    };
    material(RoadRibbons::Road, "RibbonRoad", { 0.34f, 0.35f, 0.40f }, 0.75f);
    material(RoadRibbons::Path, "RibbonPath", { 0.78f, 0.60f, 0.40f }, 0.85f);
    material(RoadRibbons::Edge, "RibbonEdge", { 0.88f, 0.84f, 0.74f }, 0.7f);
    material(RoadRibbons::Line, "RibbonLine", { 0.98f, 0.80f, 0.25f }, 0.7f);
    material(RoadRibbons::Rail, "RibbonRail", { 0.86f, 0.30f, 0.24f }, 0.5f);
    material(RoadRibbons::Post, "RibbonPost", { 0.95f, 0.93f, 0.88f }, 0.6f);
}

void Ribbons::placeWaiting()
{
    std::size_t left = m_built.empty() ? m_waiting.size() : 1;
    std::erase_if(m_waiting, [&](glm::ivec2 chunk)
    {
        if (left == 0) return false;
        constexpr float AROUND = 40.0f; // Metres. Pieces begin in the chunk and may end beyond it
        for (const glm::vec2 corner : { glm::vec2(0, 0), glm::vec2(1, 0), glm::vec2(0, 1), glm::vec2(1, 1) })
        {
            const glm::vec2 at = glm::vec2(chunk) * RoadRibbons::CHUNK - AROUND + corner * (RoadRibbons::CHUNK + 2.0f * AROUND);
            if (!m_land.isLoaded(at.x, at.y)) return false;
        }
        RoadRibbons::Part part = m_land.ribbons().build(chunk, [this](float x, float z) { return m_land.heightAt(x, z); });
        --left;
        if (part.mesh.indices.empty()) return true;
        for (ModelVertex& vertex : part.mesh.vertices) vertex.material = m_materials[vertex.material];
        Built built{ std::make_unique<Model>(), nullptr, part.mesh.lowest, part.mesh.highest };
        built.model->build(part.mesh.vertices, part.mesh.indices);
        built.batch = std::make_unique<ModelBatch>(*built.model);
        built.batch->setInstances({ ModelInstance::make(part.mesh.origin, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f) });
        m_built.push_back(std::move(built));
        for (const RoadRibbons::Solid& solid : part.solids) m_collision.addProp(solid.shape, solid.place);
        return true;
    });
}

void Ribbons::draw(const glm::mat4& viewProj, const glm::vec3& camera, float range) const
{
    const Frustum frustum(viewProj);
    for (const Built& chunk : m_built)
    {
        const glm::vec3 low = chunk.lowest - camera, high = chunk.highest - camera;
        if (glm::length(glm::max(glm::max(low, -high), glm::vec3(0.0f))) > range || !frustum.mayContain(low, high)) continue;
        chunk.batch->draw();
    }
}
