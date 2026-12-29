/**
 * @file WalkerRide.cpp
 * @brief Getting into a walker in the real game, driving it from the cockpit and from behind, and getting out.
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
        g.wait(1);
        const auto start = E.getTransform(c->m_player).pos;
        ck("no walker without a line in the level", c->m_vehicles->m_vehicles.empty());
        ck("finds room for one", c->m_vehicles->addVehicle("Walker", {start.x + 4, start.z - 3}, {-0.6f, 0.8f}) && c->m_vehicles->m_vehicles.size() == 1);
        g.run(5);
        auto& parked = c->m_vehicles->m_vehicles[0];
        auto& w = static_cast<Walker&>(*parked.vehicle);
        const glm::vec3 stood = w.position();
        const auto solid = [&](glm::vec3 at)
        {
            bool touches = false;
            c->m_collision.forEachPropContact(at, .3f, [&](const glm::vec3&, float, float) { touches = true; });
            return touches;
        };
        ck("it stands on the ground, and is solid", w.isResting() && solid(stood + glm::vec3(0, .7f, 0)) &&
                                                        std::abs(stood.y - c->heightAt(stood.x, stood.z)) < .2f);
        ck("on foot nobody gets in", !c->m_ride->useVehicle() && c->m_ride->m_riding == Ride::Riding::No);

        // An open, level place to drive south from
        const auto open = [&](float x, float z)
        {
            if (c->heightAt(x, z) < c->m_seaLevel + 3) return false;
            for (int i = -10; i < 36; i += 2)
                for (int j = -10; j <= 10; j += 2)
                {
                    if (c->normalAt(x + j, z + i).y < .97f) return false;
                    if (solid({x + j, c->heightAt(x + j, z + i) + .7f, z + i}) || solid({x + j + 1, c->heightAt(x + j + 1, z + i + 1) + .7f, z + i + 1})) return false;
                }
            return true;
        };
        float X = start.x, Z = start.z;
        for (int ring = 1; ring < 40 && !open(X, Z); ring++)
            for (int i = 0; i < 16 && !open(X, Z); i++)
                X = start.x + ring * 12 * std::cos(i * .3927f), Z = start.z + ring * 12 * std::sin(i * .3927f);
        ck("there is an open place to drive", open(X, Z));
        const auto putWalker = [&]
        {
            for (auto& b : P.bodies()) // Nobody else there
                if (std::hypot(b.position.x - X, b.position.z - Z) < 60) b.position.y = c->heightAt(b.position.x += 150, b.position.z) + b.radius + 1;
            const Walker::World world{.height = [&](float x, float z) { return c->heightAt(x, z); },
                                      .normal = [&](float x, float z) { const auto n = c->normalAt(x, z); return glm::vec3(n.x, n.y, n.z); }};
            w = Walker(w.frame(), {X, 0, Z}, {0, 1}, world);
            parked.isSolid = false;
            g.run(3);
        };

        for (int kind = 0; kind < 3; kind++)
        {
            putWalker();
            c->becomeCharacter(kind);
            g.wait(.6f);
            auto rider = [&]() -> sf::Vector3f { return E.getTransform(c->m_played->m_character).pos; };
            auto place = [&](glm::vec2 way, float away) // Next to it, looking at it
            {
                auto& b = P.bodies()[E.getOrb(c->m_played->m_character).body];
                const glm::vec2 at = glm::vec2(w.position().x, w.position().z) - way * away;
                b.position = {at.x, c->heightAt(at.x, at.y) + b.radius + .05, at.y};
                b.velocity = {0, 0, 0};
                c->m_played->m_characterControl.reset(way);
            };
            place({1, 0}, 5);
            g.run(3);
            g.act(InputAction::Interact), in.interact = false;
            ck("too far away to get in", c->m_ride->m_riding == Ride::Riding::No);
            place({1, 0}, 1.8f);
            g.wait(.4f);
            if (kind == 0) c->m_played->m_followCamera.style = 1, g.wait(1.2f), g.snap("walker_beside"), c->m_played->m_followCamera.style = 0;
            const std::size_t bodies = P.bodies().size();
            g.act(InputAction::Interact), in.interact = false;
            ck("gets in when it is close", c->m_ride->m_riding == Ride::Riding::Entering);
            g.wait(1.6f);
            const auto seat = w.onBody(w.build().seat);
            const float radius = E.getOrb(c->m_played->m_character).radius;
            ck("sits in the seat", c->m_ride->m_riding == Ride::Riding::Seated && E.getOrb(c->m_played->m_character).body < 0 &&
                                       std::abs(rider().y - seat.y - radius) < .05f && std::hypot(rider().x - seat.x, rider().z - seat.z) < .1f);
            const auto eye = E.getTransform(c->m_camera).pos;
            ck("the camera is in the cockpit", c->m_ride->m_inCockpit == 1 && (eye - rider()).length() < .7f);
            ck("and the walker does not block itself", !solid(w.position() + glm::vec3(0, .7f, 0)));
            if (kind == 0) g.snap("walker_cockpit");

            ck("it turned to where the character looked", glm::dot(w.heading(), {1, 0}) > .99f);

            // Drives off, looking around
            c->m_ride->m_lookingTo = {0, 1};
            g.wait(.8f);
            const glm::vec3 from = w.position();
            float fastest = 0, jolt = 0;
            sf::Clock clock;
            glm::vec3 last = w.position();
            in.forward = true;
            while (clock.getElapsedTime().asSeconds() < 2.5f)
            {
                in.sprint = clock.getElapsedTime().asSeconds() > 1.2f;
                in.mouseDelta = {clock.getElapsedTime().asSeconds() < .8f ? 1.5f : 0, 0};
                g.run(1);
                fastest = std::max(fastest, glm::length(glm::vec2(w.velocity().x, w.velocity().z)));
                jolt = std::max(jolt, glm::distance(last, w.position()));
                last = w.position();
            }
            printf("  went %.1f m, up to %.1f m/s, at most %.2f m in a frame\n", glm::distance(from, w.position()), fastest, jolt);
            ck("walks and runs", glm::distance(from, w.position()) > 5 && fastest > 5.5f && jolt < .9f);
            const auto feet = E.getTransform(c->m_player).pos;
            ck("the player goes along", glm::distance(glm::vec3(feet.x, feet.y, feet.z), w.position()) < .01f);
            if (kind == 0)
            {
                g.snap("walker_running");
                g.act(InputAction::SwitchView);
                c->m_played->m_followCamera.style = 1;
                g.wait(1.5f);
                ck("V looks at it from behind", c->m_ride->m_inCockpit == 0 && c->m_ride->m_riding == Ride::Riding::Seated &&
                                                    (E.getTransform(c->m_camera).pos - rider()).length() > 2);
                g.snap("walker_behind");
                c->m_played->m_followCamera.style = 0;
                g.act(InputAction::SwitchView);
                g.wait(1);
                ck("and V goes back in", c->m_ride->m_inCockpit == 1);
            }

            // Out again, at full speed
            in.forward = in.sprint = false;
            g.act(InputAction::Interact), in.interact = false;
            g.wait(2.6f);
            const auto out = rider();
            const float away = std::hypot(out.x - w.position().x, out.z - w.position().z);
            printf("  got out %.2f m from it\n", away);
            ck("stops and gets out beside it", c->m_ride->m_riding == Ride::Riding::No && away > 1.1f && away < 3 &&
                                                   std::abs(out.y - c->heightAt(out.x, out.z) - radius) < .25f);
            ck("is an orb again", E.getOrb(c->m_played->m_character).body >= 0 && std::abs(int(P.bodies().size()) - int(bodies)) < 12);
            ck("the walker stays, and is solid again", w.isResting() && parked.isSolid && solid(w.position() + glm::vec3(0, .7f, 0)));
            printf("  cockpit %.2f, camera %.1f m away\n", c->m_ride->m_inCockpit, (E.getTransform(c->m_camera).pos - out).length());
            ck("the camera is behind the character again", c->m_ride->m_inCockpit == 0 && (E.getTransform(c->m_camera).pos - out).length() > 5);
        }

        // Into the nearest tree or fence post, and it must not get through
        std::vector<glm::vec3> trees;
        for (auto& group : c->m_placedProps->m_propGroups)
            if (group.model == Assets::Instance().getModel("BalsamFir"))
                for (auto& tree : group.placed) trees.push_back(glm::vec3(tree.positionAndScale));
        if (!trees.empty())
        {
            const glm::vec3 tree = *std::ranges::min_element(trees, {}, [&](auto& t) { return glm::distance(t, w.position()); });
            float nearest = 1e9f;
            c->m_ride->useVehicle();
            c->m_ride->m_ridden = 0, c->m_ride->m_riding = Ride::Riding::Seated;
            const int body = E.getOrb(c->m_played->m_character).body;
            if (body >= 0) c->m_orbs->removeOrbBody(body);
            w.m_position = {tree.x, c->heightAt(tree.x, tree.z + 5), tree.z + 5};
            c->m_ride->m_lookingTo = {0, -1};
            in.forward = true;
            for (sf::Clock k; k.getElapsedTime().asSeconds() < 3;)
            {
                g.run(1);
                nearest = std::min(nearest, std::hypot(w.position().x - tree.x, w.position().z - tree.z));
            }
            in = CInput();
            printf("  came within %.2f m of the middle of a tree\n", nearest);
            ck("does not walk through a tree", nearest > Walker::RADIUS && nearest < 3);
        }

        c->m_gameTimeOfDay = 23;
        g.wait(1);
        g.snap("walker_night");
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
