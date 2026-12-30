/**
 * @file EdgesOfProps.cpp
 * @brief Something exactly on the edge of a prop, far from the corner of the map, where floats are a millimetre apart.
 */

#include "environment/CollisionWorld.cpp"
#include <cmath>
#include <cstdio>
#include <glm/gtc/quaternion.hpp>
#include <random>

int main()
{
    std::mt19937 rng(5);
    const auto random = [&](float low, float high) { return std::uniform_real_distribution<float>(low, high)(rng); };
    int touched = 0, broken = 0, stuck = 0;
    for (int n = 0; n < 4000; ++n)
    {
        const ModelInstance place = ModelInstance::make({ random(8000, 20000), 20, random(8000, 20000) },
                                                        glm::angleAxis(random(0, 6.28f), glm::vec3(0, 1, 0)), random(0.05f, 2));
        const float wide = random(0.02f, 1), deep = random(0.02f, 1);
        const ModelCollider box{ convexOutline({ { -wide, -deep }, { -wide, deep }, { wide, deep }, { wide, -deep } }), 0, 2, {} };
        CollisionWorld world;
        world.addProp(box, place);
        const auto outline = world.m_props[0].outline;
        for (std::size_t i = 0; i < outline.size(); ++i)
            for (const float along : { 0.0f, 0.25f, 0.5f, 0.9f })
            {
                const glm::vec2 at = glm::mix(outline[i], outline[(i + 1) % outline.size()], along);
                world.forEachPropContact({ at.x, 20.05f, at.y }, 0.4f, [&](const glm::vec3& normal, float depth, float speed)
                {
                    ++touched;
                    broken += !(std::abs(glm::length(normal) - 1) < 0.01f) || !std::isfinite(depth) || !std::isfinite(speed);
                });
                glm::vec3 velocity(1, 0, 0);
                const sf::Vector2f to = world.slide({ at.x, at.y }, { at.x + 0.1f, at.y }, 0.016f, { .radius = 0.4f, .feet = 20, .head = 21 }, velocity);
                stuck += !std::isfinite(to.x + to.y + velocity.x + velocity.z);
            }
    }
    printf("  %d touched, %d without a direction, %d slides to nowhere\n", touched, broken, stuck);
    printf("%s  something on the edge of a prop is pushed in a direction\n", touched > 50000 && !broken ? "PASS" : "FAIL");
    printf("%s  and slides to a real place\n", stuck ? "FAIL" : "PASS");
    return broken || stuck;
}
