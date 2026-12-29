/**
 * @file BuggyRide.cpp
 * @brief Getting into a buggy in the real game, driving it from the cockpit and from behind, into orbs and trees, and getting out.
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
        ck("finds room for one", c->m_vehicles->addVehicle("Buggy", {start.x + 5, start.z - 4}, {-0.6f, 0.8f}) && c->m_vehicles->m_vehicles.size() == 1);
        g.run(5);
        auto& parked = c->m_vehicles->m_vehicles[0];
        auto& b = static_cast<Buggy&>(*parked.vehicle);
        auto& engine = Assets::Instance().getSound("Engine");
        const auto solid = [&](glm::vec3 at)
        {
            bool touches = false;
            c->m_collision.forEachPropContact(at, .3f, [&](const glm::vec3&, float, float) { touches = true; });
            return touches;
        };
        ck("it stands on the ground, and is solid", b.isResting() && solid(b.position() + glm::vec3(0, .6f, 0)) &&
                                                        std::abs(b.position().y - c->heightAt(b.position().x, b.position().z)) < .2f);
        ck("its engine is off", engine.getStatus() != sf::Sound::Status::Playing);

        // An open, level place to drive south from
        const auto open = [&](float x, float z)
        {
            if (c->heightAt(x, z) < c->m_seaLevel + 3) return false;
            for (int i = -10; i < 50; i += 2)
                for (int j = -10; j <= 10; j += 2)
                {
                    if (c->normalAt(x + j, z + i).y < .96f) return false;
                    if (solid({x + j, c->heightAt(x + j, z + i) + .7f, z + i}) || solid({x + j + 1, c->heightAt(x + j + 1, z + i + 1) + .7f, z + i + 1})) return false;
                }
            return true;
        };
        float X = start.x, Z = start.z;
        for (int ring = 1; ring < 40 && !open(X, Z); ring++)
            for (int i = 0; i < 16 && !open(X, Z); i++)
                X = start.x + ring * 12 * std::cos(i * .3927f), Z = start.z + ring * 12 * std::sin(i * .3927f);
        ck("there is an open place to drive", open(X, Z));
        const Vehicle::World world{.height = [&](float x, float z) { return c->heightAt(x, z); },
                                   .normal = [&](float x, float z) { const auto n = c->normalAt(x, z); return glm::vec3(n.x, n.y, n.z); }};
        const auto putBuggy = [&](float x, float z, glm::vec2 heading)
        {
            b = Buggy(b.m_frame, {x, 0, z}, heading, world);
            parked.isSolid = false;
        };
        const auto clearOrbs = [&]
        {
            for (auto& o : P.bodies())
                if (std::hypot(o.position.x - X, o.position.z - Z) < 70) o.position.y = c->heightAt(o.position.x += 170, o.position.z) + o.radius + 1;
        };
        const auto rider = [&]() -> sf::Vector3f { return E.getTransform(c->m_played->m_character).pos; };

        for (int kind = 0; kind < 3; kind++)
        {
            clearOrbs();
            putBuggy(X, Z, {0, 1});
            g.run(3);
            c->becomeCharacter(kind);
            g.wait(.6f);
            const auto place = [&](glm::vec2 way, float away) // Next to it, looking at it
            {
                auto& o = P.bodies()[E.getOrb(c->m_played->m_character).body];
                const glm::vec2 at = glm::vec2(b.position().x, b.position().z) - way * away;
                o.position = {at.x, c->heightAt(at.x, at.y) + o.radius + .05, at.y};
                o.velocity = {0, 0, 0};
                c->m_played->m_characterControl.reset(way);
            };
            place({1, 0}, 5);
            g.run(3);
            g.act(InputAction::Interact), in.interact = false;
            ck("too far away to get in", c->m_ride->m_riding == Ride::Riding::No);
            place({1, 0}, 2);
            g.wait(.4f);
            if (kind == 0) c->m_played->m_followCamera.style = 1, g.wait(1.2f), g.snap("buggy_beside"), c->m_played->m_followCamera.style = 0;
            g.act(InputAction::Interact), in.interact = false;
            ck("gets in when it is close", c->m_ride->m_riding == Ride::Riding::Entering);
            g.wait(1.8f);
            const auto seat = b.onBody(b.build().seat);
            const float radius = E.getOrb(c->m_played->m_character).radius;
            ck("sits in the seat", c->m_ride->m_riding == Ride::Riding::Seated && E.getOrb(c->m_played->m_character).body < 0 &&
                                       std::abs(rider().y - seat.y - radius) < .06f && std::hypot(rider().x - seat.x, rider().z - seat.z) < .12f);
            ck("the camera is in the cockpit", c->m_ride->m_inCockpit == 1 && glm::distance(c->m_ride->m_cockpitEye, b.onBody(b.build().eyes)) < .1f);
            ck("the buggy has not turned to the driver, but the view to the buggy", glm::dot(b.heading(), {0, 1}) > .98f && glm::dot(c->m_ride->m_lookingTo, b.heading()) > .97f);
            ck("its engine runs", engine.getStatus() == sf::Sound::Status::Playing);
            if (kind == 0) g.snap("buggy_cockpit");

            // The mouse looks around, and does not steer
            const glm::vec2 before = b.heading();
            for (int i = 0; i < 20; i++) in.mouseDelta = {12, 0}, g.run(1);
            in.mouseDelta = {0, 0};
            const float looked = std::abs(Heading::angleTo(b.heading(), c->m_ride->m_lookingTo));
            printf("  looked round by %.2f\n", looked);
            ck("the mouse looks around without steering", looked > .1f && glm::dot(before, b.heading()) > .9999f);
            if (kind == 0) g.snap("buggy_looking");

            const glm::vec3 from = b.position();
            glm::vec3 last = from;
            float fastest = 0, jolt = 0, lowest = 9;
            in.forward = true;
            for (sf::Clock k; k.getElapsedTime().asSeconds() < 3;)
            {
                in.right = k.getElapsedTime().asSeconds() > 2.2f;
                g.run(1);
                fastest = std::max(fastest, glm::length(b.velocity()));
                jolt = std::max(jolt, glm::distance(last, b.position()));
                lowest = std::min(lowest, (b.body().rotation * glm::vec3(0, 1, 0)).y);
                last = b.position();
            }
            printf("  went %.1f m, up to %.1f m/s, at most %.2f m in a frame, upright %.2f\n", glm::distance(from, b.position()), fastest, jolt, lowest);
            ck("drives", glm::distance(from, b.position()) > 12 && fastest > 9 && fastest < 24 && jolt < 2.4f && lowest > .8f);
            ck("D steers to the right", Heading::angleTo(glm::vec2(0, 1), b.heading()) * Heading::angleTo(glm::vec2(0, 1), glm::vec2(-1, .01f)) > .02f);
            ck("the view goes back to the way ahead", std::abs(Heading::angleTo(b.heading(), c->m_ride->m_lookingTo)) < .15f);
            const auto feet = E.getTransform(c->m_player).pos;
            ck("the player goes along", glm::distance(glm::vec3(feet.x, feet.y, feet.z), b.position()) < .01f);
            if (kind == 0)
            {
                g.snap("buggy_driving");
                in.right = false;
                g.act(InputAction::SwitchView);
                c->m_played->m_followCamera.style = 1;
                in.forward = false;
                g.wait(1.3f);
                ck("V looks at it from behind", c->m_ride->m_inCockpit == 0 && (E.getTransform(c->m_camera).pos - rider()).length() > 2);
                g.snap("buggy_behind");
                c->m_played->m_followCamera.style = 0;
                g.act(InputAction::SwitchView);
                g.wait(1);
                ck("and V goes back in", c->m_ride->m_inCockpit == 1);
            }

            in.forward = in.right = false;
            g.act(InputAction::Interact), in.interact = false;
            g.wait(4);
            const auto out = rider();
            const float away = std::hypot(out.x - b.position().x, out.z - b.position().z);
            printf("  got out %.2f m from it\n", away);
            ck("stops and gets out beside it", c->m_ride->m_riding == Ride::Riding::No && away > 1.1f && away < 3.2f &&
                                                   std::abs(out.y - c->heightAt(out.x, out.z) - radius) < .25f);
            ck("is an orb again", E.getOrb(c->m_played->m_character).body >= 0);
            ck("the buggy stays, and is solid again", b.isResting() && parked.isSolid && solid(b.position() + glm::vec3(0, .6f, 0)));
            ck("its engine stops", engine.getStatus() != sf::Sound::Status::Playing);
        }

        // Back in, and into some orbs
        const auto sitDown = [&]
        {
            const int body = E.getOrb(c->m_played->m_character).body;
            if (body >= 0) c->m_orbs->removeOrbBody(body);
            c->m_ride->m_ridden = 0, c->m_ride->m_riding = Ride::Riding::Seated;
        };
        clearOrbs();
        putBuggy(X, Z, {0, 1});
        sitDown();
        c->m_ride->m_lookingTo = {0, 1};
        g.run(3);
        std::vector<SoAEntityHandle> hit;
        for (auto& o : P.bodies())
        {
            if (hit.size() == 4) break;
            const float z = Z + 9 + 5 * hit.size(), x = X + (hit.size() % 2 ? .4f : -.4f);
            o.position = {x, c->heightAt(x, z) + o.radius, z};
            o.velocity = {0, 0, 0};
            hit.push_back(o.owner);
        }
        float deepest = 0, thrown = 0, slowest = 99;
        in.forward = true;
        for (sf::Clock k; k.getElapsedTime().asSeconds() < 3.5f;)
        {
            g.run(1);
            if (b.position().z > Z + 7) slowest = std::min(slowest, glm::length(b.velocity()));
            for (auto owner : hit)
            {
                const int i = E.getOrb(owner).body;
                if (i < 0) continue;
                const auto& o = P.bodies()[i];
                deepest = std::max(deepest, o.radius - float(glm::distance(o.position, glm::dvec3(b.position()) + glm::dvec3(0, .5, 0))));
                thrown = std::max(thrown, glm::length(o.velocity));
            }
        }
        in.forward = false;
        printf("  hit %zu orbs: thrown at up to %.1f m/s, slowed to %.1f m/s, went %.1f m\n", hit.size(), thrown, slowest, b.position().z - Z);
        ck("knocks orbs away", hit.size() == 4 && thrown > 3 && thrown < 40 && deepest < .4f);
        ck("and drives on", b.position().z - Z > 18 && (b.body().rotation * glm::vec3(0, 1, 0)).y > .8f);

        // Into the nearest tree, and it must not get through
        std::vector<glm::vec3> trees;
        for (auto& group : c->m_placedProps->m_propGroups)
            if (group.model == Assets::Instance().getModel("BalsamFir"))
                for (auto& tree : group.placed) trees.push_back(glm::vec3(tree.positionAndScale));
        ck("there are trees", !trees.empty());
        if (!trees.empty())
        {
            const glm::vec3 tree = *std::ranges::min_element(trees, {}, [&](auto& t) { return glm::distance(t, b.position()); });
            putBuggy(tree.x, tree.z + 7, {0, -1});
            sitDown();
            float nearest = 1e9f;
            in.forward = true;
            for (sf::Clock k; k.getElapsedTime().asSeconds() < 3;)
            {
                g.run(1);
                for (float end : {-.5f, .5f})
                    nearest = std::min(nearest, std::hypot(b.position().x + b.heading().x * end - tree.x, b.position().z + b.heading().y * end - tree.z));
            }
            in = CInput();
            printf("  its ends came within %.2f m of the middle of a tree\n", nearest);
            ck("does not drive through a tree", nearest > b.build().radius && nearest < 4);
        }

        c->m_gameTimeOfDay = 23;
        g.wait(1);
        g.snap("buggy_night");
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
