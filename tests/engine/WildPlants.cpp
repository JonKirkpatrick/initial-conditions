/**
 * @file WildPlants.cpp
 * @brief Land that plants itself, in the real game: on the ground, out of the way, solid near the player, and quick enough to fly over.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};

int main(int, char** arguments)
{
    const bool flying = std::string(arguments[1]) == "flying";
    {
        TestGame g;
        auto     c = g.camp;
        auto&    E = c->m_entityManager;
        if (c->m_played->m_playsCharacter) c->leaveCharacter();
        ck("a level without a seed plants nothing", !c->m_wildPlants);
        const auto solidShapes = [&] { return c->m_collision.m_props.size() - c->m_collision.m_freeProps.size(); };
        const size_t before = solidShapes();

        c->m_plantSeed = 1497;
        g.run(3);
        ck("a seed makes it grow", c->m_wildPlants && c->m_wildPlants->m_trees.size() > 500);
        if (!c->m_wildPlants) return 1;
        auto& wild   = *c->m_wildPlants;
        auto& player = E.getTransform(c->m_player);
        const auto count = [](const WildPlants::Cells& cells) { size_t n = 0; for (auto& [key, cell] : cells) n += cell.plants.size(); return n; };

        if (!flying)
        {
            printf("  %zu trees and %zu plants around, %zu solid\n", count(wild.m_trees), count(wild.m_plants), solidShapes() - before);
            ck("there are woods, and plants between them", count(wild.m_trees) > 20000 && count(wild.m_plants) > 500);

            bool grounded = true, clear = true;
            for (auto* cells : {&wild.m_trees, &wild.m_plants, &wild.m_rocks})
                for (auto& [key, cell] : *cells)
                    for (auto& plant : cell.plants)
                    {
                        const glm::vec3 at(plant.instance.positionAndScale);
                        grounded &= std::abs(at.y - c->heightAt(at.x, at.z)) < .01f && at.y > c->m_land->stillWaterAt(at.x, at.z);
                    }
            ck("everything stands on dry ground", grounded);
            for (auto& group : c->m_placedProps->m_propGroups)
                for (auto& prop : group.placed)
                    for (auto& [key, cell] : wild.m_trees)
                    {
                        const glm::vec2 corner = glm::vec2(cell.at) * 128.f, p(prop.positionAndScale.x, prop.positionAndScale.z);
                        if (glm::distance(p, glm::clamp(p, corner, corner + 128.f)) > 3) continue;
                        for (auto& plant : cell.plants) clear &= glm::distance(p, {plant.instance.positionAndScale.x, plant.instance.positionAndScale.z}) > 2.5f;
                    }
            ck("no tree stands in a prop or fence", clear);

            bool levels = true;
            for (auto& kind : wild.m_kinds)
            {
                const Model& model = kind.model->model();
                const bool   tree  = !model.colliders().empty();
                levels &= model.level(2).count * 2 < model.level(0).count && (!tree || (model.level(1).count * 2 < model.level(0).count && model.level(3).count <= 50 * 3));
            }
            ck("every model has its simpler versions", levels && wild.m_kinds.size() == 22);

            // Walk into the nearest trunk
            const WildPlants::Placed* nearest = nullptr;
            float best = 1e9f;
            for (auto& [key, cell] : wild.m_trees)
                for (auto& plant : cell.plants)
                {
                    const float d = glm::distance(glm::vec2(plant.instance.positionAndScale.x, plant.instance.positionAndScale.z), glm::vec2(player.pos.x, player.pos.z));
                    if (d < best) best = d, nearest = &plant;
                }
            const glm::vec3 trunk(nearest->instance.positionAndScale);
            const CollisionWorld::Body body{.3f, trunk.y + .1f, trunk.y + 1.7f};
            glm::vec3 velocity(5, 0, 0);
            const auto end = c->m_collision.slide({trunk.x - 2, trunk.z}, {trunk.x, trunk.z}, .4f, body, velocity);
            printf("  the nearest tree is %.0f m away; walking into it ends %.2f m from its middle\n", best, glm::distance(glm::vec2(end.x, end.y), glm::vec2(trunk.x, trunk.z)));
            ck("its trunk is solid", glm::distance(glm::vec2(end.x, end.y), glm::vec2(trunk.x, trunk.z)) > .45f);

            // Everything is given back, and grows again the same
            const size_t trees = count(wild.m_trees), solid = solidShapes();
            wild.keepClear(wild.m_keepClear, c->m_collision);
            ck("forgetting plants frees their shapes", solidShapes() == before && count(wild.m_trees) == 0);
            g.run(3);
            ck("the same wood grows again", count(wild.m_trees) == trees && solidShapes() == solid);
            g.snap("wild_plants");

            // North-west of the town lies a real forest, and at the Goulds real fields
            const auto treesIn = [&](float x, float z, Cover cover)
            {
                for (int k = 0; k < 900 && (k < 3 || !c->m_land->isLoaded(x, z) || !c->m_land->isLoaded(x + 600, z + 600) || !c->m_land->isLoaded(x - 600, z - 600)); k++)
                    player.pos = {x, c->heightAt(x, z) + 40, z}, player.velocity = {}, g.run(1);
                wild.keepClear(wild.m_keepClear, c->m_collision);
                g.run(3);
                size_t trees = 0, texels = 0;
                for (float dx = -500; dx <= 500; dx += 4) for (float dz = -500; dz <= 500; dz += 4) texels += c->m_land->coverAt(x + dx, z + dz) == size_t(cover);
                for (auto& [key, cell] : wild.m_trees)
                    for (auto& plant : cell.plants)
                    {
                        const glm::vec3 at(plant.instance.positionAndScale);
                        trees += std::abs(at.x - x) <= 500 && std::abs(at.z - z) <= 500 && c->m_land->coverAt(at.x, at.z) == size_t(cover);
                    }
                const float hectares = texels * 16 / 10000.f;
                printf("  %.0f hectares with %.1f trees on each\n", hectares, trees / hectares);
                return hectares > 5 ? trees / hectares : -1.f;
            };
            const float forest = treesIn(6500, 4700, Cover::Woods), fields = treesIn(6300, 15200, Cover::Field);
            ck("forests are where they really are", forest > 40);
            ck("and so are fields", fields >= 0 && fields < 6);
        }
        else
        {
            // At the speed of the biplane in a dive, over new land
            const float height = c->heightAt(player.pos.x, player.pos.z) + 90;
            const auto  start  = player.pos;
            std::vector<float> took;
            size_t fewest = 1e9, behind = 0;
            for (sf::Clock clock; clock.getElapsedTime().asSeconds() < 25;)
            {
                const float t = clock.getElapsedTime().asSeconds();
                player.pos = {start.x - 100 * t, height, start.z - 40 * t};
                sf::Clock update;
                c->updateWildPlants();
                took.push_back(update.getElapsedTime().asSeconds() * 1000);
                g.run(1);
                fewest = std::min(fewest, wild.m_trees.size());

                // Cells within half the sight that should have grown by now
                if (took.size() % 20) continue;
                const auto camera = E.getTransform(c->m_camera).pos;
                const glm::ivec2 middle(glm::floor(glm::vec2(camera.x, camera.z) / 128.f));
                size_t missing = 0;
                for (int z = -11; z <= 11; z++) for (int x = -11; x <= 11; x++)
                    missing += std::ranges::none_of(wild.m_trees, [&](auto& entry) { return entry.second.at == middle + glm::ivec2(x, z); });
                behind = std::max(behind, missing);
            }
            std::ranges::sort(took);
            printf("  growing took %.2f ms in most frames, %.2f in the slowest of a hundred; at most %zu cells were behind\n", took[took.size() / 2], took[took.size() * 99 / 100], behind);
            ck("growing keeps up with the flight", behind == 0 && fewest > 500);
            ck("and does not hold up a frame", took[took.size() * 99 / 100] < 6);
            ck("the shapes left behind are given back", c->m_collision.m_props.size() < 90000);
        }
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures != 0;
}
