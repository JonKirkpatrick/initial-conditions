/**
 * @file WildPlants.h
 * @brief Keeps the plants that grew by themselves around the camera, and draws them.
 */

#pragma once
#include "environment/PlantGrowth.h"
#include "renderer/Model.h"

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class CollisionWorld;
class Frustum;

/**
 * @brief Plants the land cell by cell as the camera moves, and forgets what is left behind.
 *
 * Trees and rocks reach to the horizon and get simpler with distance. Smaller plants only grow near the camera.
 * Trunks and rocks near the player are solid. All methods belong to the thread that draws.
 */
class WildPlants {
public:
    static constexpr float TREE_SIGHT  = 3000.0f; ///< Metres from the camera to the last trees.
    static constexpr float PLANT_SIGHT = 140.0f;  ///< And to the last of the smaller plants.
    static constexpr float SOLID_RANGE = 1100.0f; ///< Metres from the player within which trunks are solid. Far more than anyone can cover before it is looked at again.

    /**
     * @param modelOf Gives the model with a name, or nullptr if there is none.
     */
    WildPlants(const PlantKinds& kinds, std::uint32_t seed, const std::function<const Model*(const std::string&)>& modelOf);
    ~WildPlants();
    WildPlants(const WildPlants&) = delete;
    WildPlants& operator=(const WildPlants&) = delete;

    /// Changes which places stay free, and plants everything anew.
    void keepClear(std::vector<KeepClear> places, CollisionWorld& collision);

    /**
     * @brief Plants what has come within sight, a little in every frame, nearest first.
     * @param isLoaded Tells whether the height of the land is known at a world X and Z.
     */
    void update(glm::vec2 camera, glm::vec2 player, const PlantGround& ground,
                const std::function<bool(float x, float z)>& isLoaded, CollisionWorld& collision);

    /// What a pass over the plants draws.
    struct View {
        glm::mat4 viewProj;             ///< From positions relative to the camera.
        glm::vec3 camera;               ///< World position.
        float     treeRange  = TREE_SIGHT;  ///< Metres from the camera.
        float     plantRange = PLANT_SIGHT;
    };

    /// Draws what is in view with the current program, which must be one of the mesh programs.
    void draw(const View& view);

    /// What the last call of draw() drew.
    struct Drawn {
        std::size_t trees = 0, plants = 0, rocks = 0, triangles = 0;
    };
    const Drawn& drawn() const { return m_drawn; }

private:
    struct Placed {
        ModelInstance instance;
        std::uint32_t kind;
    };
    struct Cell {
        glm::ivec2                 at;
        float                      lowest = 0.0f, highest = 0.0f; ///< Ground under its plants.
        std::vector<Placed>        plants;
        std::vector<std::uint32_t> solid; ///< Shapes in the collision world.
        bool                       isSolid = false;
    };
    using Cells = std::unordered_map<std::uint64_t, Cell>;

    void plantAround(PlantSize size, Cells& cells, glm::vec2 centre, float sight, const PlantGround& ground,
                     const std::function<bool(float, float)>& isLoaded, CollisionWorld& collision);
    void setSolid(Cell& cell, bool solid, CollisionWorld& collision);
    void gather(const Cells& cells, PlantSize size, const Frustum& frustum, const View& view);

    struct Kind {
        std::unique_ptr<ModelLevels> model;
        float                        bends = 0.0f;
        std::array<std::vector<ModelInstance>, Model::LEVELS> visible; ///< Filled anew by every draw.
    };
    /// How far a plant reaches sideways and up, in metres.
    struct Extent {
        float radius = 0.0f, height = 0.0f;
    };
    std::array<Extent, 3>        m_largest; ///< For each PlantSize.
    std::vector<Kind>            m_kinds;
    std::unique_ptr<PlantGrowth> m_growth;
    std::vector<KeepClear>       m_keepClear;
    Cells                        m_trees, m_plants, m_rocks;
    GLuint                       m_instances = 0;
    Drawn                        m_drawn;
};
