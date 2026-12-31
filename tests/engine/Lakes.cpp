/**
 * @file Lakes.cpp
 * @brief Lakes and rivers above the sea in the real game: swimming in Quidi Vidi Lake, characters and a boat on it, and a river that carries things along.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};

int main()
{
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& P = c->m_characters->m_physics;
        auto& in = E.getInput(c->m_player);
        auto& player = E.getTransform(c->m_player);
        auto& land = *c->m_land;
        c->m_weather.changesByItself = false;
        c->m_windSpeed = 4;

        const glm::vec2 lake(12700, 5780);
        const auto go = [&](glm::vec2 to, float up)
        {
            for (int k = 0; k < 600 && (k < 5 || !land.isLoaded(to.x, to.y) || !land.isLoaded(to.x + 900, to.y) || !land.isLoaded(to.x - 900, to.y)); k++)
                player.pos = {to.x, land.stillWaterAt(to.x, to.y) + up, to.y}, player.velocity = {}, g.run(1);
        };
        if (c->m_played->playsCharacter()) c->leaveCharacter();
        go(lake, 5);

        // The water, and where it ends
        const float level = land.stillWaterAt(lake.x, lake.y);
        printf("  the lake lies at %.2f m, %.2f m deep\n", level, level - c->heightAt(lake.x, lake.y));
        ck("there is a lake above the sea", level > 2 && level < 8 && c->heightAt(lake.x, lake.y) < level - 2);
        int wet = 0, uneven = 0, dry = 0, flooded = 0, ends = 0;
        for (float x = -700; x < 700; x += 7)
            for (float z = -500; z < 500; z += 7)
            {
                const glm::vec2 at = lake + glm::vec2(x, z);
                const float ground = c->heightAt(at.x, at.y), water = land.stillWaterAt(at.x, at.y);
                if (water > ground && water > .1f) wet++, uneven += std::abs(land.seaAt(at.x, at.y).height - water) > 1e-3f;
                else dry++, flooded += land.isInland(at.x, at.y) && water > ground;
            }
        printf("  %d places wet and %d dry\n", wet, dry);
        ck("with land around it", wet > 3000 && dry > 3000 && uneven == 0 && flooded == 0);
        const auto& patches = c->m_oceanPass->m_inlandPatches;
        ck("it is drawn", patches.m_patches.size() > 20 && std::ranges::count_if(patches.m_patches, [](auto& p) { return p.second.count > 0; }) > 5);

        // On foot
        go(lake, .5f);
        g.wait(2);
        const auto& phys = E.getPhysics(c->m_player);
        ck("whoever falls in swims", phys.isSwimming && std::abs(player.pos.y - level) < 2);
        g.snap("lake_swimming");
        c->m_onFoot->m_isDiving = true;
        in.crouch = true;
        g.wait(1.2f);
        ck("and dives", c->isCameraUnderwater());
        g.snap("lake_diving");
        in.crouch = false;
        in.jump = true;
        g.wait(3);
        in.jump = false;
        ck("and comes up again", !c->isCameraUnderwater());

        // As a character
        c->becomeCharacter(0);
        g.run(2); // It has no body before that
        const auto body = [&]() -> BallBody& { return P.bodies()[E.getBall(c->m_played->m_character).body]; };
        body().position = {lake.x, level + 1, lake.y};
        body().velocity = {};
        c->m_played->m_characterControl.reset({0, -1});
        g.wait(3);
        ck("a character floats", c->m_played->m_characterControl.isSwimming() && std::abs(body().position.y - level) < .6f);
        const glm::dvec3 from = body().position;
        in.forward = true;
        g.wait(3);
        in.forward = false;
        printf("  swam %.1f m in 3 s\n", glm::distance(from, body().position));
        ck("and swims", glm::distance(from, body().position) > 3);
        const auto& eye = E.getTransform(c->m_camera).pos;
        ck("the camera stays above the water", eye.y > land.seaAt(eye.x, eye.z).height);
        g.snap("lake_character");

        // A boat, put in where one can wade to it
        ck("a boat finds a place by the shore", c->m_vehicles->addVehicle("Watercraft", lake + glm::vec2(-160, 0), {1, 0})
                                                    || c->m_vehicles->addVehicle("Watercraft", {12420, 5990}, {1, 0}));
        if (!c->m_vehicles->m_vehicles.empty())
        {
            auto& boat = *c->m_vehicles->m_vehicles.back().vehicle;
            const auto at = boat.position();
            printf("  the boat is at %.0f %.0f, %.2f m above the lake\n", at.x, at.z, at.y - level);
            ck("on the lake", std::abs(at.y - level) < 1);
            g.wait(3);
            ck("where it stays", glm::distance(at, boat.position()) < 1.5f && boat.isAfloat());
        }

        // A river runs down, and takes a character with it
        const glm::vec2 river(8940, 11572);
        c->leaveCharacter();
        go(river, 3);
        glm::vec2 fast(0);
        float pace = 0;
        int still = 0, uphill = 0;
        for (float x = -60; x < 60; x += 2)
            for (float z = -60; z < 60; z += 2)
            {
                const glm::vec2 q = river + glm::vec2(x, z);
                const auto s = land.seaAt(q.x, q.y);
                if (!land.isInland(q.x, q.y) || s.height < c->heightAt(q.x, q.y) + .6f) continue;
                const float speed = std::hypot(s.velocity.x, s.velocity.z);
                still++;
                uphill += speed > .3f && land.stillWaterAt(q.x + s.velocity.x / speed * .2f, q.y + s.velocity.z / speed * .2f) > s.height + .001f;
                if (speed > pace) pace = speed, fast = q;
            }
        printf("  %d places in the river, up to %.1f m/s, %d uphill\n", still, pace, uphill);
        ck("rivers run downhill", still > 50 && pace > .5f && pace <= 2.6f && uphill * 20 < still);
        c->becomeCharacter(1);
        g.run(2);
        body().position = {fast.x, land.stillWaterAt(fast.x, fast.y) + .3, fast.y};
        body().velocity = {};
        const double high = body().position.y;
        g.wait(4);
        printf("  carried %.1f m, %.2f m down\n", glm::length(glm::dvec2(body().position.x - fast.x, body().position.z - fast.y)), high - body().position.y);
        ck("and carry along whoever floats in them", glm::length(glm::dvec2(body().position.x - fast.x, body().position.z - fast.y)) > .7);
        g.snap("river_character");
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures ? 1 : 0;
}
