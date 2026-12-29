/**
 * @file BiplaneRide.cpp
 * @brief Getting into a biplane in the real game, flying it from the cockpit and from behind, landing, and getting out.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};

int main()
{
    {
        TestGame g;
        auto c = g.camp;
        using Riding = Ride::Riding;
        auto& E = c->m_entityManager;
        auto& P = c->m_orbs->m_orbPhysics;
        auto& in = E.getInput(c->m_player);
        auto& engine = Assets::Instance().getSound("Engine");
        g.wait(1);
        const auto start = E.getTransform(c->m_player).pos;
        const auto solid = [&](glm::vec3 at)
        {
            bool touches = false;
            c->m_collision.forEachPropContact(at, .3f, [&](const glm::vec3&, float, float) { touches = true; });
            return touches;
        };

        // An open, level place to take off from, to the south
        const auto open = [&](float x, float z)
        {
            if (c->heightAt(x, z) < c->m_seaLevel + 3) return false;
            for (int i = -10; i < 60; i += 3)
                for (int j = -5; j <= 5; j += 2)
                {
                    if (c->normalAt(x + j, z + i).y < .96f) return false;
                    if (solid({x + j, c->heightAt(x + j, z + i) + .7f, z + i})) return false;
                }
            return true;
        };
        float X = start.x, Z = start.z;
        for (int ring = 1; ring < 40 && !open(X, Z); ring++)
            for (int i = 0; i < 16 && !open(X, Z); i++)
                X = start.x + ring * 12 * std::cos(i * .3927f), Z = start.z + ring * 12 * std::sin(i * .3927f);
        ck("there is an open place to take off", open(X, Z));
        ck("finds room for one", c->m_vehicles->addVehicle("Biplane", {X, Z}, {0, 1}) && c->m_vehicles->m_vehicles.size() == 1);
        g.run(5);
        auto& parked = c->m_vehicles->m_vehicles[0];
        auto& b = static_cast<Biplane&>(*parked.vehicle);
        const Biplane fresh = b;
        ck("it stands on the ground, and is solid", b.isResting() && parked.isSolid && solid(b.position() + glm::vec3(0, .9f, .5f)));
        ck("one can walk under its top wing, but not through the lower one",
           !solid(b.position() + glm::vec3(1.2f, 1.5f, .9f)) && solid(b.position() + glm::vec3(2, .7f, .4f)));

        const auto rider = [&]() -> sf::Vector3f { return E.getTransform(c->m_played->m_character).pos; };
        const auto above = [&] { return b.position().y - c->heightAt(b.position().x, b.position().z); };
        const auto clearOrbs = [&]
        {
            for (auto& o : P.bodies())
                if (!c->isDirected(o.owner) && std::hypot(o.position.x - X, o.position.z - Z) < 90) o.position.y = c->heightAt(o.position.x += 200, o.position.z) + o.radius + 1;
        };
        const auto camera = [&] { const auto p = E.getTransform(c->m_camera).pos; return glm::vec3(p.x, p.y, p.z); };
        const auto mouse = [&](float x, float y, int frames) { for (int i = 0; i < frames; i++) in.mouseDelta = {x, y}, g.run(1); in.mouseDelta = {0, 0}; };

        for (int kind = 0; kind < 3; kind++)
        {
            b = fresh, parked.isSolid = false;
            clearOrbs();
            c->becomeCharacter(kind);
            g.wait(.5f);
            auto& o = P.bodies()[E.getOrb(c->m_played->m_character).body];
            const glm::vec2 beside(b.position().x + 1.9f, b.position().z - 1.2f);
            o.position = {beside.x, c->heightAt(beside.x, beside.y) + o.radius + .05, beside.y};
            o.velocity = {0, 0, 0};
            c->m_played->m_characterControl.reset(glm::normalize(glm::vec2(b.position().x, b.position().z) - beside));
            g.wait(.4f);
            if (kind == 0) c->m_played->m_followCamera.style = 1, g.wait(1.2f), g.snap("biplane_beside"), c->m_played->m_followCamera.style = 0;
            g.act(InputAction::Interact), in.interact = false;
            ck("gets in when it is close", c->m_ride->m_riding == Riding::Entering);
            g.wait(1.6f);
            const auto seat = b.onBody(b.build().seat);
            const float radius = E.getOrb(c->m_played->m_character).radius;
            ck("sits in the seat", c->m_ride->m_riding == Riding::Seated && glm::distance(glm::vec3(rider().x, rider().y, rider().z), seat + b.body().rotation * glm::vec3(0, radius, 0)) < .1f);
            ck("the view has turned to its nose", c->m_ride->m_inCockpit == 1 && glm::dot(c->m_ride->m_lookingTo, b.heading()) > .95f);
            ck("its engine runs", engine.getStatus() == sf::Sound::Status::Playing);
            if (kind == 0) g.snap("biplane_cockpit");

            // Off the ground with W alone, and then the mouse flies it
            clearOrbs();
            c->m_ride->m_lookingTo = b.heading(), c->m_ride->m_lookingUp = 0;
            const glm::vec3 from = b.position();
            in.forward = true;
            sf::Clock k;
            while (!b.isInAir() && k.getElapsedTime().asSeconds() < 8) g.run(1);
            printf("  off the ground after %.1f s and %.0f m, at %.1f m/s\n", k.getElapsedTime().asSeconds(), glm::distance(from, b.position()), glm::length(b.velocity()));
            ck("takes off", b.isInAir() && glm::distance(from, b.position()) < 60);
            mouse(0, -10, 20);
            ck("the mouse points it up", c->m_ride->m_lookingUp > .3f);
            g.wait(3.5f);
            printf("  %.0f m up at %.1f m/s, pitch %.2f\n", above(), glm::length(b.velocity()), b.pitch());
            ck("climbs", above() > 12 && b.pitch() > .3f);
            g.act(InputAction::Interact), in.interact = false;
            g.run(3);
            ck("nobody gets out up there", c->m_ride->m_riding == Riding::Seated);
            const auto feet = E.getTransform(c->m_player).pos;
            ck("the player goes along", glm::distance(glm::vec3(feet.x, feet.y, feet.z), b.position()) < .01f);

            c->m_ride->m_lookingUp = .1f;
            const glm::vec2 way = b.heading();
            for (int i = 0; i < 30; i++) mouse(16, 0, 1);
            g.wait(.6f);
            ck("and leans into a turn to the right", b.roll() > .3f);
            if (kind == 0) g.snap("biplane_turning");
            g.wait(2);
            printf("  turned by %.2f, off the view by %.2f\n", Heading::angleTo(way, b.heading()), Heading::angleTo(b.heading(), c->m_ride->m_lookingTo));
            ck("turns to where the mouse looks", Heading::angleTo(way, b.heading()) > .5f && std::abs(Heading::angleTo(b.heading(), c->m_ride->m_lookingTo)) < .2f);

            if (kind == 0)
            {
                // From behind, over a good stretch of land
                g.act(InputAction::SwitchView);
                c->m_ride->m_lookingUp = .25f;
                g.wait(2);
                g.snap("biplane_behind");
                float nearest = 99, furthest = 0, jolt = 0, slowest = 0;
                glm::vec3 last = camera() - b.position();
                bool stays = true;
                const glm::vec3 there = b.position();
                for (sf::Clock t; t.getElapsedTime().asSeconds() < 10;)
                {
                    c->m_ride->m_lookingUp = above() < 60 ? .3f : 0.f;
                    sf::Clock frame;
                    g.run(1);
                    slowest = std::max(slowest, frame.getElapsedTime().asSeconds());
                    const glm::vec3 now = camera() - b.position();
                    nearest = std::min(nearest, glm::length(now)), furthest = std::max(furthest, glm::length(now));
                    if (t.getElapsedTime().asSeconds() > .3f) jolt = std::max(jolt, glm::distance(now, last)); // Saving the picture took a while
                    last = now;
                    stays &= above() > .5f;
                }
                printf("  flew %.0f m, camera %.1f to %.1f m away, at most %.2f m in a frame, slowest frame %.0f ms\n", glm::distance(there, b.position()), nearest, furthest, jolt, slowest * 1000);
                ck("flies over the land as it loads", stays && glm::distance(there, b.position()) > 150);
                ck("the camera follows smoothly", nearest > 8 && furthest < 32 && jolt < 1.2f);
                in.right = true;
                g.wait(.75f);
                g.snap("biplane_rolling");
                const float rolled = b.roll();
                in.right = false;
                g.wait(3);
                ck("D rolls it over, and it levels out by itself", std::abs(rolled) > 1.2f && std::abs(b.roll()) < .15f);
                g.act(InputAction::SwitchView);
                c->m_ride->m_lookingUp = -.25f;
                g.wait(1);
                g.snap("biplane_diving");
            }

            // Back to the same place, to land there
            in.forward = false, in.backward = true;
            clearOrbs();
            b.m_centre = {X, c->heightAt(X, Z) + 6, Z}, b.m_yaw = 3.14159f, b.m_pitch = 0, b.m_roll = 0, b.m_velocity = {0, 0, 16}, b.m_throttle = .2f;
            c->m_ride->m_lookingTo = {0, 1}, c->m_ride->m_lookingUp = -.2f;
            g.wait(4);
            in.backward = false;
            ck("lands", !b.isInAir());
            g.act(InputAction::Interact), in.interact = false;
            for (sf::Clock t; c->m_ride->m_riding != Riding::No && t.getElapsedTime().asSeconds() < 8;) g.run(1);
            g.wait(.7f);
            const float away = std::hypot(rider().x - b.position().x, rider().z - b.position().z);
            printf("  got out %.2f m from it, %.2f m above the ground\n", away, rider().y - c->heightAt(rider().x, rider().z));
            ck("gets out beside it", c->m_ride->m_riding == Riding::No && E.getOrb(c->m_played->m_character).body >= 0 && away > 1 && away < 4.5f &&
                                         std::abs(rider().y - c->heightAt(rider().x, rider().z) - radius) < .5f);
            ck("its engine stops, and it is solid again", engine.getStatus() != sf::Sound::Status::Playing && parked.isSolid && b.isResting());
        }
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
