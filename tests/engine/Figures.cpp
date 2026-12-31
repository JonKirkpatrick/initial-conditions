/**
 * @file Figures.cpp
 * @brief Characters with arms and legs in the real game: moving, rolling, driving, and being drawn instead of an orb.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};

int main()
{
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& P = c->m_orbs->m_orbPhysics;
        auto& in = E.getInput(c->m_player);
        const auto who = [&] { return c->m_played->m_character; };
        const auto body = [&]() -> OrbBody& { return P.bodies()[E.getOrb(who()).body]; };
        const auto figure = [&] { return c->m_figures->of(who()); };
        const auto speed = [&] { return std::hypot(body().velocity.x, body().velocity.z); };
        c->m_weather.changesByItself = false;
        g.wait(1);

        const auto home = E.getTransform(c->m_player).pos;
        c->becomeCharacter(3); // A bird
        g.wait(.3f);
        ck("one without arms and legs is an orb", !E.getOrb(who()).isFigure && !figure() && !c->m_played->m_characterControl.settings.walks);
        ck("and has no eyes of its own", c->m_figures->m_eyes.count() == 0);

        c->becomeCharacter(0);
        g.wait(1);
        ck("Yaro has arms and legs", E.getOrb(who()).isFigure && figure() && c->m_played->m_characterControl.settings.walks);
        ck("there is only one body", c->m_figures->m_bodies.size() == 1);
        ck("with two eyes", c->m_figures->m_eyes.count() == 2);
        const auto soleHeight = [&]
        {
            const auto& joints = figure()->joints();
            const glm::vec3 r = joints[Figure::FootR].position, l = joints[Figure::FootL].position;
            return std::max(r.y - c->m_land->floorAt(r.x, r.y + .5f, r.z), l.y - c->m_land->floorAt(l.x, l.y + .5f, l.z));
        };
        ck("both feet are on the ground", soleHeight() > 0 && soleHeight() < .16f);

        // Walks at an even height, without hopping
        in.forward = true;
        g.wait(.6f);
        float quickest = 0, bob = 0;
        int   steps = 0, hops = 0;
        for (int i = 0; i < 60; i++)
        {
            g.run(1);
            steps += int(figure()->steps().size()), hops += c->m_played->m_characterControl.hasHopped();
            quickest = std::max(quickest, speed());
            const auto p = E.getTransform(who()).pos;
            bob = std::max(bob, std::abs(p.y - E.getOrb(who()).radius - c->m_land->floorAt(p.x, p.y, p.z)));
        }
        printf("  %.1f m/s, %d steps, %d hops, %.2f m off the ground\n", quickest, steps, hops, bob);
        ck("it runs", quickest > 4.5f && quickest < 7);
        ck("step by step, without hopping", steps >= 2 && hops == 0 && bob < .2f);
        in.forward = false;
        g.wait(.6f);
        ck("it stops when let go", speed() < .2f);

        in.special = in.forward = true;
        g.wait(1);
        ck("it rolls", c->m_played->m_characterControl.isRolling() && figure()->joints()[Figure::HairFlat].scale > .9f
                           && figure()->joints()[Figure::Hair].scale < .1f);
        in = CInput();
        g.wait(1.5f);
        ck("and gets up again", !c->m_played->m_characterControl.isRolling() && (body().orientation * glm::vec3(0, 1, 0)).y > .9f
                                    && figure()->joints()[Figure::Hair].scale > .9f);

        // Tomo springs on his cap instead
        c->becomeCharacter(1);
        g.wait(.5f);
        ck("Tomo has arms and legs too", figure() && c->m_figures->m_bodies.size() == 1 && c->m_figures->m_eyes.count() == 2);
        const auto level = [&] { return E.getTransform(who()).pos.y; };
        const float low = level();
        in.special = true;
        g.run(3);
        in.special = false;
        float high = 0, upside = 1, unseen = 0;
        int   springs = 0;
        for (sf::Clock k; k.getElapsedTime().asSeconds() < 3.5f;)
        {
            g.run(1);
            springs += c->m_played->m_characterControl.hasHopped();
            high   = std::max(high, level() - low);
            upside = std::min(upside, (figure()->joints()[Figure::Body].rotation * glm::vec3(0, 1, 0)).y);
            const auto camera = E.getTransform(c->m_camera);
            const auto p = E.getTransform(who()).pos;
            const glm::vec3 seen = glm::inverse(camera.orientation()) * glm::vec3(p.x - camera.pos.x, p.y - camera.pos.y, p.z - camera.pos.z);
            unseen = std::max(unseen, std::abs(seen.y / seen.z) / std::tan(E.getCamera(c->m_camera).fovY / 2));
        }
        printf("  springs %d times, %.1f m high, at most %.2f of the way from the middle of the picture\n", springs, high, unseen);
        ck("he springs up off his cap", springs == 1 && high > 3.5f && high < 5 && upside < -.95f);
        ck("and stays in the picture", unseen < .8f);
        ck("and stands again", !c->m_played->m_characterControl.isOnCap() && (figure()->joints()[Figure::Body].rotation * glm::vec3(0, 1, 0)).y > .98f);

        // The last one is at the shore of bin/open_world.txt
        const auto start = E.getTransform(who()).pos;
        const bool found = c->m_vehicles->addVehicle("Walker", {start.x + 5, start.z - 4}, {-.6f, .8f})
                        && c->m_vehicles->addVehicle("Buggy", {start.x - 6, start.z - 5}, {.6f, .8f})
                        && c->m_vehicles->addVehicle("Biplane", {start.x + 20, start.z + 16}, {0, 1})
                        && c->m_vehicles->addVehicle("Watercraft", {home.x + 1440, home.z - 1410}, {.7f, -.7f});
        ck("there is one of each vehicle", found && c->m_vehicles->all().size() == 4);
        for (int i = 0; i < int(c->m_vehicles->all().size()); i++)
        {
            const Vehicle& v = c->m_vehicles->at(i);
            const glm::vec2 ahead = v.heading(), out(ahead.y, -ahead.x), at(v.position().x, v.position().z);
            const glm::vec2 from = at + out * (v.build().reach.x + .7f) - ahead * v.build().door;
            in = CInput();
            body().position = {from.x, std::max(c->heightAt(from.x, from.y), c->m_seaLevel - .3f) + .5f, from.y};
            body().velocity = body().spin = glm::vec3(0);
            c->m_played->m_characterControl.reset(-out);
            g.wait(v.build().floats ? 3 : .7f);
            const bool gotIn = c->m_ride->useVehicle();
            ck("it gets into a vehicle", gotIn);
            if (!gotIn) continue;
            g.wait(3);
            const auto seat = c->m_ride->seat();
            ck("and is seated", seat && seat->in > .99f);
            float off = 0;
            const Figure::Part hands[]{Figure::HandR, Figure::HandL};
            for (int k = 0; k < 2 && seat; k++) off = std::max(off, glm::distance(figure()->joints()[hands[k]].position, seat->grips[k]));
            printf("  hands %.2f m from the controls\n", off);
            ck("with its hands at the controls", off < .2f);
            ck("nobody sees their own head from the cockpit", c->m_figures->m_insideKind >= 0 && c->m_figures->m_eyes.count() == 0);
            for (int k = 0; k < 4 && c->m_ride->isRiding(); k++) c->m_ride->useVehicle(), g.wait(1.5f);
            ck("it gets out again", !c->m_ride->isRiding() && !c->m_ride->seat() && c->m_figures->m_eyes.count() == 2);
        }

        // Ojo glides
        c->becomeCharacter(2);
        g.wait(.5f);
        ck("Ojo has arms and legs too, and the one before is gone", figure() && c->m_figures->m_bodies.size() == 1 && c->m_figures->m_eyes.count() == 2);
        in = CInput();
        body().position = {home.x, c->heightAt(home.x, home.z) + 30.f, home.z};
        body().velocity = body().spin = glm::vec3(0);
        in.special = in.forward = true;
        g.wait(2);
        printf("  glides at %.1f m/s, and falls at %.1f\n", glm::length(glm::vec2(body().velocity.x, body().velocity.z)), -body().velocity.y);
        ck("she glides on her wings", c->m_played->m_characterControl.isGliding() && body().velocity.y > -3 && glm::length(glm::vec2(body().velocity.x, body().velocity.z)) > 7
                                          && figure()->joints()[Figure::WingR].scale > .9f);
        in = CInput();
        g.wait(3.5f);
        ck("and stands with them closed", !c->m_played->m_characterControl.isGliding() && figure()->joints()[Figure::WingR].scale < .1f);
    }
    ck("no OpenGL errors", glErrs == 0);
    return failures != 0;
}
