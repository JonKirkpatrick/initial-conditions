#include "renderer/WildPlants.h"
#include "environment/CollisionWorld.h"
#include "renderer/Frustum.h"

#include <algorithm>
#include <cmath>

namespace {

std::uint64_t keyOf(glm::ivec2 cell)
{
    return static_cast<std::uint64_t>(static_cast<std::uint32_t>(cell.x)) << 32 | static_cast<std::uint32_t>(cell.y);
}

/// From a point to the nearest part of a cell.
float distanceTo(glm::ivec2 cell, float side, glm::vec2 point)
{
    const glm::vec2 corner = glm::vec2(cell) * side;
    return glm::distance(point, glm::clamp(point, corner, corner + side));
}

constexpr float PLANT_NEVER = 1.0e9f;

constexpr float USUAL_TREE = 5.5f; ///< Metres high.

/// Metres from the camera where each level of detail of a usual tree ends. Smaller plants have only two.
constexpr float TREE_LEVELS[Model::LEVELS - 1]  = { 45.0f, 170.0f, 750.0f };
constexpr float PLANT_LEVELS[Model::LEVELS - 1] = { 28.0f, 28.0f, PLANT_NEVER };

} // namespace

WildPlants::WildPlants(const PlantKinds& kinds, std::uint32_t seed, const std::function<const Model*(const std::string&)>& modelOf)
{
    std::vector<PlantKind>   growing;
    std::vector<std::string> names;
    for (const auto& [name, kind] : kinds)
    {
        if (!kind.growth) continue;
        const Model* model = modelOf(name);
        if (model == nullptr) continue;
        growing.push_back(kind);
        growing.back().radius = model->radius();
        names.push_back(name);
        const float most = kind.growth->scale.most;
        Extent& extent = m_largest[static_cast<std::size_t>(kind.growth->size)];
        extent.radius = std::max(extent.radius, model->radius() * most);
        extent.height = std::max(extent.height, model->height() * most);
        m_kinds.push_back({ std::make_unique<ModelLevels>(*model), kind.bends, {} });
    }
    std::vector<std::size_t> patchesOf;
    for (std::size_t k = 0; k < growing.size(); ++k)
    {
        const auto with = std::ranges::find(names, growing[k].growth->with);
        patchesOf.push_back(with != names.end() ? static_cast<std::size_t>(with - names.begin()) : k);
    }
    m_growth = std::make_unique<PlantGrowth>(std::move(growing), seed, std::move(patchesOf));
    glGenBuffers(1, &m_instances);
}

WildPlants::~WildPlants()
{
    glDeleteBuffers(1, &m_instances);
}

void WildPlants::setSolid(Cell& cell, bool solid, CollisionWorld& collision)
{
    if (cell.isSolid == solid) return;
    cell.isSolid = solid;
    if (solid)
    {
        for (const Placed& plant : cell.plants)
            for (const ModelCollider& shape : m_kinds[plant.kind].model->model().colliders())
                cell.solid.push_back(collision.addProp(shape, plant.instance));
        return;
    }
    for (const std::uint32_t shape : cell.solid) collision.removeProp(shape);
    cell.solid.clear();
}

void WildPlants::keepClear(std::vector<KeepClear> places, CollisionWorld& collision)
{
    m_keepClear = std::move(places);
    for (Cells* cells : { &m_trees, &m_plants, &m_rocks })
    {
        for (auto& [key, cell] : *cells) setSolid(cell, false, collision);
        cells->clear();
    }
}

void WildPlants::plantAround(PlantSize size, Cells& cells, glm::vec2 centre, float sight, const PlantGround& ground,
                             const std::function<bool(float, float)>& isLoaded, CollisionWorld& collision)
{
    const float side = PlantGrowth::cellSize(size);
    std::erase_if(cells, [&](auto& entry)
    {
        if (distanceTo(entry.second.at, side, centre) < sight + side) return false;
        setSolid(entry.second, false, collision);
        return true;
    });

    std::vector<Cell> missing;
    const glm::ivec2 from(glm::floor((centre - sight) / side)), to(glm::floor((centre + sight) / side));
    for (int z = from.y; z <= to.y; ++z)
    {
        for (int x = from.x; x <= to.x; ++x)
        {
            const glm::ivec2 at(x, z);
            if (distanceTo(at, side, centre) > sight || cells.contains(keyOf(at))) continue;
            const glm::vec2 low = glm::vec2(at) * side - PlantGrowth::LOOKS_AROUND;
            const glm::vec2 high = low + side + 2.0f * PlantGrowth::LOOKS_AROUND;
            if (!isLoaded(low.x, low.y) || !isLoaded(high.x, low.y) || !isLoaded(low.x, high.y) || !isLoaded(high.x, high.y)) continue;
            missing.push_back({ .at = at });
        }
    }
    if (missing.empty()) return;

    // At the start everything grows at once. Later a few cells per frame keep up with the fastest flight
    constexpr std::size_t PER_FRAME = 16;
    if (!cells.empty() && missing.size() > PER_FRAME)
    {
        std::ranges::nth_element(missing, missing.begin() + PER_FRAME, {}, [&](const Cell& c) { return distanceTo(c.at, side, centre); });
        missing.resize(PER_FRAME);
    }

    #pragma omp parallel for schedule(dynamic)
    for (int i = 0; i < static_cast<int>(missing.size()); ++i)
    {
        Cell& cell = missing[i];
        const std::vector<WildPlant> grown = m_growth->grow(size, cell.at, ground, m_keepClear);
        cell.plants.reserve(grown.size());
        for (const WildPlant& plant : grown)
        {
            const float y = plant.position.y;
            cell.lowest  = cell.plants.empty() ? y : std::min(cell.lowest, y);
            cell.highest = cell.plants.empty() ? y : std::max(cell.highest, y);
            ModelInstance instance = ModelInstance::make(plant.position, glm::angleAxis(plant.yaw, glm::vec3(0.0f, 1.0f, 0.0f)),
                                                         plant.scale, 1.0f, 0.0f, m_kinds[plant.kind].bends);
            instance.stretchAndRise.w = plant.variety;
            cell.plants.push_back({ instance, static_cast<std::uint32_t>(plant.kind) });
        }
    }
    for (Cell& cell : missing)
    {
        const std::uint64_t key = keyOf(cell.at);
        cells.emplace(key, std::move(cell));
    }
}

void WildPlants::update(glm::vec2 camera, glm::vec2 player, const PlantGround& ground,
                        const std::function<bool(float x, float z)>& isLoaded, CollisionWorld& collision)
{
    if (m_kinds.empty()) return;
    plantAround(PlantSize::Tree, m_trees, camera, TREE_SIGHT, ground, isLoaded, collision);
    plantAround(PlantSize::Rock, m_rocks, camera, TREE_SIGHT, ground, isLoaded, collision);
    plantAround(PlantSize::Plant, m_plants, camera, PLANT_SIGHT, ground, isLoaded, collision);

    // The gap keeps cells at the edge from changing again and again
    constexpr float GAP = 100.0f;
    for (Cells* cells : { &m_trees, &m_rocks })
    {
        for (auto& [key, cell] : *cells)
        {
            const float distance = distanceTo(cell.at, PlantGrowth::TREE_CELL, player);
            if (distance < SOLID_RANGE) setSolid(cell, true, collision);
            else if (distance > SOLID_RANGE + GAP) setSolid(cell, false, collision);
        }
    }
}

void WildPlants::gather(const Cells& cells, PlantSize size, const Frustum& frustum, const View& view)
{
    const bool  trees  = size != PlantSize::Plant; // Rocks are seen as far
    std::size_t& count = size == PlantSize::Tree ? m_drawn.trees : size == PlantSize::Rock ? m_drawn.rocks : m_drawn.plants;
    const float side   = PlantGrowth::cellSize(size);
    const float sight  = trees ? TREE_SIGHT : PLANT_SIGHT;
    const float range  = std::min(sight, trees ? view.treeRange : view.plantRange);
    const float shrink = trees ? 0.88f * sight : 0.70f * sight; // From here on they get smaller, so that none appears at once
    const auto [reach, tall] = m_largest[static_cast<std::size_t>(size)];
    const auto& levels = trees ? TREE_LEVELS : PLANT_LEVELS;

    for (const auto& [key, cell] : cells)
    {
        if (cell.plants.empty()) continue;
        const glm::vec2 corner = glm::vec2(cell.at) * side;
        const glm::vec3 low  = glm::vec3(corner.x - reach, cell.lowest - 1.0f, corner.y - reach) - view.camera;
        const glm::vec3 high = glm::vec3(corner.x + side + reach, cell.highest + tall + 1.0f, corner.y + side + reach) - view.camera;
        const glm::vec3 nearest = glm::clamp(glm::vec3(0.0f), low, high);
        if (glm::dot(nearest, nearest) > range * range) continue;

        if (!frustum.mayContain(low, high)) continue;
        const bool whole = frustum.contains(low, high);

        for (const Placed& plant : cell.plants)
        {
            const glm::vec3 offset = glm::vec3(plant.instance.positionAndScale) - view.camera;
            const float squared = glm::dot(offset, offset);
            if (squared > range * range) continue;
            const Model& model = m_kinds[plant.kind].model->model();
            const float  scale = plant.instance.positionAndScale.w, radius = 1.2f * model.radius() * scale, height = model.height() * scale;
            if (!whole && !frustum.mayContain(offset - glm::vec3(radius, 1.0f, radius), offset + glm::vec3(radius, height, radius))) continue;

            // Each changes at a distance of its own, so that no ring of changes goes along with the camera
            const float distance = std::sqrt(squared);
            const float size     = trees ? std::pow(std::max(height / USUAL_TREE, 0.5f), 0.75f) : 1.0f; // Large ones show more
            const float felt     = distance * (0.88f + 0.24f * plant.instance.stretchAndRise.w) / size;
            const int   level    = felt < levels[0] ? 0 : felt < levels[1] ? 1 : felt < levels[2] ? 2 : 3;
            auto& list = m_kinds[plant.kind].visible[level];
            list.push_back(plant.instance);
            if (distance > shrink) list.back().positionAndScale.w *= (sight - distance) / (sight - shrink);
            ++count;
        }
    }
}

void WildPlants::draw(const View& view)
{
    m_drawn = {};
    for (Kind& kind : m_kinds)
        for (auto& list : kind.visible) list.clear();

    const Frustum frustum(view.viewProj);
    if (view.treeRange > 0.0f) gather(m_trees, PlantSize::Tree, frustum, view);
    if (view.treeRange > 0.0f) gather(m_rocks, PlantSize::Rock, frustum, view);
    if (view.plantRange > 0.0f) gather(m_plants, PlantSize::Plant, frustum, view);
    const std::size_t total = m_drawn.trees + m_drawn.plants + m_drawn.rocks;
    if (total == 0) return;

    glBindBuffer(GL_ARRAY_BUFFER, m_instances);
    glBufferData(GL_ARRAY_BUFFER, total * sizeof(ModelInstance), nullptr, GL_STREAM_DRAW);
    std::size_t first = 0;
    for (const Kind& kind : m_kinds)
    {
        for (const auto& list : kind.visible)
        {
            if (list.empty()) continue;
            glBufferSubData(GL_ARRAY_BUFFER, first * sizeof(ModelInstance), list.size() * sizeof(ModelInstance), list.data());
            first += list.size();
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    first = 0;
    for (const Kind& kind : m_kinds)
    {
        for (int level = 0; level < Model::LEVELS; ++level)
        {
            const std::size_t count = kind.visible[level].size();
            if (count == 0) continue;
            kind.model->draw(level, m_instances, first, static_cast<GLsizei>(count));
            m_drawn.triangles += count * kind.model->model().level(level).count / 3;
            first += count;
        }
    }
}
