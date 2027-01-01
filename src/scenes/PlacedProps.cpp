#include "scenes/PlacedProps.h"
#include "core/Assets.h"
#include "core/WorldCoordinates.hpp"
#include "environment/CollisionWorld.h"
#include "environment/FencePlacements.h"
#include "environment/Land.h"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <iostream>

namespace WCS = WorldCoordinates::Square;

/// How far a model's collision shapes reach along its X axis, in metres.
static float lengthOf(const Model& model)
{
    float length = 0.0f;
    for (const ModelCollider& shape : model.colliders())
        for (const glm::vec2& corner : shape.outline) length = std::max(length, corner.x);
    return length;
}

PlacedProps::PlacedProps(Land& land, CollisionWorld& collision, std::vector<BridgeLine> bridges)
    : m_land(land), m_collision(collision), m_waitingBridges(std::move(bridges))
{
}

void PlacedProps::loadProps(const std::string& propsPath, const std::string& fencesPath, const PlantKinds& plantKinds)
{
    PropPlacements props;
    if (!propsPath.empty()) props = loadPropPlacements(propsPath);
    if (!fencesPath.empty())
    {
        for (auto& [name, pieces] : loadFences(fencesPath))
            props[name].insert(props[name].end(), pieces.begin(), pieces.end());
    }
    if (props.empty()) return;

    const TerrainManifest& manifest = m_land.manifest();
    constexpr float TILE_SIZE = WCS::kTexelSizeM * WCS::kTileResolution;
    const sf::Vector2f worldSize(
        (manifest.tileBoundsLowerRight.col - manifest.tileBoundsUpperLeft.col + 1) * TILE_SIZE,
        (manifest.tileBoundsLowerRight.row - manifest.tileBoundsUpperLeft.row + 1) * TILE_SIZE);

    std::size_t total = 0;
    for (auto& [name, placements] : props)
    {
        const Model* model = Assets::Instance().getModel(name);
        if (model == nullptr)
        {
            std::cerr << "Props: no model named " << name << " in assets.txt" << std::endl;
            continue;
        }

        const std::size_t outside = std::erase_if(placements, [&](const PropPlacement& p)
        {
            const auto isOutside = [&](sf::Vector2f point)
            {
                return point.x < 0.0f || point.x >= worldSize.x || point.y < 0.0f || point.y >= worldSize.y;
            };
            return isOutside(p.position)
                || (p.footing != PropPlacement::Footing::Point && (isOutside(p.ends[0]) || isOutside(p.ends[1])));
        });
        if (outside > 0)
        {
            std::cerr << "Props: skipped " << outside << " " << name
                      << " outside the map" << std::endl;
        }

        total += placements.size();
        const auto kind = plantKinds.find(name);
        m_propGroups.push_back({ .model = model, .batch = std::make_unique<ModelBatch>(*model), .waiting = std::move(placements),
                                 .bends = kind != plantKinds.end() ? kind->second.bends : 0.0f });
    }
    std::cout << "Loaded " << total << " props" << std::endl;
}

void PlacedProps::put(const std::string& name, const PropPlacement& place)
{
    const Model* model = Assets::Instance().getModel(name);
    if (model == nullptr) return;
    auto group = std::ranges::find(m_propGroups, model, &PropGroup::model);
    if (group == m_propGroups.end())
        group = m_propGroups.insert(group, PropGroup{ .model = model, .batch = std::make_unique<ModelBatch>(*model) });
    group->waiting.push_back(place);
}

void PlacedProps::take(const std::string& name)
{
    const Model* model = Assets::Instance().getModel(name);
    const auto   group = std::ranges::find(m_propGroups, model, &PropGroup::model);
    if (model == nullptr || group == m_propGroups.end()) return;
    for (const std::uint32_t shape : group->solid) m_collision.removeProp(shape);
    group->solid.clear();
    group->waiting.clear();
    group->placed.clear();
    group->batch->setInstances(group->placed); // The group stays, as others know it by its index
}

void PlacedProps::draw() const
{
    for (const PropGroup& group : m_propGroups) group.batch->draw();
}

void PlacedProps::drawColliders() const
{
    for (const PropGroup& group : m_propGroups) group.batch->drawColliders();
}

glm::vec2 PlacedProps::directionOf(float yaw)
{
    return { std::cos(glm::radians(yaw)), -std::sin(glm::radians(yaw)) };
}

float PlacedProps::gateTilt(const Model& gate, const glm::vec3& hinge, float yaw) const
{
    const float length = lengthOf(gate);

    // The gap below the gate is enough for bumps close to the hinge
    constexpr int SAMPLES = 8, FIRST = 2;
    const glm::vec2 direction = directionOf(yaw);
    float tilt = 0.0f;
    for (int i = FIRST; i <= SAMPLES; ++i)
    {
        const float along  = length * static_cast<float>(i) / SAMPLES;
        const float ground = m_land.heightAt(hinge.x + direction.x * along, hinge.z + direction.y * along);
        if (along > 0.0f) tilt = std::max(tilt, (ground - hinge.y) / along);
    }
    return tilt;
}

std::vector<PlacedProps::Hung> PlacedProps::placeWaitingProps()
{
    std::vector<Hung> hung;
    for (PropGroup& group : m_propGroups)
    {
        const std::size_t placed = std::erase_if(group.waiting, [&](const PropPlacement& p)
        {
            const auto [x, z] = p.position;
            const auto hasTerrain = [&](sf::Vector2f point)
            {
                return m_land.isLoaded(point.x, point.y);
            };
            if (!hasTerrain(p.position)) return false;

            float height = m_land.heightAt(x, z), rise = 0.0f;
            if (p.footing != PropPlacement::Footing::Point)
            {
                const auto& [from, to] = p.ends;
                if (!hasTerrain(from) || !hasTerrain(to)) return false;

                const sf::Vector2f middle = (from + to) * 0.5f;
                const float start = m_land.heightAt(from.x, from.y), end = m_land.heightAt(to.x, to.y);
                if (p.footing == PropPlacement::Footing::Slanted) rise = (end - start) / p.length;
                else
                {
                    height = std::max({ start, end, m_land.heightAt(middle.x, middle.y) });
                    float depth = 0.0f; // How far it reaches into the ground
                    for (const ModelCollider& shape : group.model->colliders()) depth = std::max(depth, -shape.bottom);
                    if (depth > 0.0f && height - std::min(start, end) > depth)
                    {
                        std::cerr << "Props: the ground at " << middle.x << ", " << middle.y
                                  << " is too steep for a gate, so a post hangs in the air" << std::endl;
                    }
                    if (p.footing == PropPlacement::Footing::Hinged) rise = gateTilt(*group.model, { x, height, z }, p.yaw - p.swing);
                }
            }

            group.placed.push_back(ModelInstance::make(
                { x, height, z },
                glm::angleAxis(glm::radians(p.yaw - p.swing), glm::vec3(0.0f, 1.0f, 0.0f)),
                p.scale, p.stretch, rise, group.bends));
            std::vector<std::uint32_t> shapes;
            for (const ModelCollider& shape : group.model->colliders())
                shapes.push_back(m_collision.addProp(shape, group.placed.back()));
            group.solid.insert(group.solid.end(), shapes.begin(), shapes.end());

            if (p.footing == PropPlacement::Footing::Hinged)
            {
                hung.push_back({
                    .group     = static_cast<std::size_t>(&group - m_propGroups.data()),
                    .index     = group.placed.size() - 1,
                    .shapes    = std::move(shapes),
                    .hinge     = { x, height, z },
                    .length    = lengthOf(*group.model),
                    .closedYaw = p.yaw,
                    .swing     = p.swing });
            }
            return true;
        });
        if (placed > 0) group.batch->setInstances(group.placed);
    }
    return hung;
}

void PlacedProps::placeWaitingBridges()
{
    if (m_waitingBridges.empty()) return;
    const auto hasTerrain = [&](glm::vec2 place)
    {
        return m_land.isLoaded(place.x, place.y);
    };
    std::erase_if(m_waitingBridges, [&](const BridgeLine& line)
    {
        // Also past its ends, where one gets on
        const glm::vec2 past = glm::normalize(line.to - line.from) * (Bridge::LANDING + 3.0f);
        if (!hasTerrain(line.from) || !hasTerrain(line.to) || !hasTerrain(line.from - past) || !hasTerrain(line.to + past)) return false;
        addBridge(line);
        return true;
    });
}

void PlacedProps::addBridge(const BridgeLine& line)
{
    const Bridge bridge(line, [this](float x, float z) { return m_land.heightAt(x, z); });
    const std::vector<Bridge::Piece> pieces = bridge.pieces();
    for (const Bridge::Piece& piece : pieces)
    {
        if (Assets::Instance().getModel(piece.model) != nullptr) continue;
        std::cerr << "Bridges: no model named " << piece.model << " in assets.txt" << std::endl;
        return;
    }

    std::vector<PropGroup*> changed;
    m_propGroups.reserve(m_propGroups.size() + pieces.size()); // So that the pointers stay good
    for (const Bridge::Piece& piece : pieces)
    {
        const Model* model = Assets::Instance().getModel(piece.model);
        auto group = std::ranges::find(m_propGroups, model, &PropGroup::model);
        if (group == m_propGroups.end())
            group = m_propGroups.insert(group, PropGroup{ .model = model, .batch = std::make_unique<ModelBatch>(*model) });
        group->placed.push_back(piece.place);
        for (const ModelCollider& shape : model->colliders()) m_collision.addProp(shape, piece.place);
        if (std::ranges::find(changed, &*group) == changed.end()) changed.push_back(&*group);
    }
    for (const PropGroup* group : changed) group->batch->setInstances(group->placed);
    m_land.addBridge(bridge);
}
