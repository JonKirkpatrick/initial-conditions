/**
 * @file WatercraftRide.cpp
 * @brief Getting into a boat from the shore in the real game, driving, diving and leaping with it, and getting out while afloat.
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
        auto& player = E.getTransform(c->m_player);
        c->m_windSpeed = 4;
        g.wait(1);

        // As in bin/open_world.txt
        const glm::vec2 shore(player.pos.x + 1440, player.pos.z - 1410);
        ck("finds water for one", c->m_vehicles->addVehicle("Watercraft", shore, {.7f, -.7f}) && c->m_vehicles->m_vehicles.size() == 1);
        auto& parked = c->m_vehicles->m_vehicles[0];
        auto& b = static_cast<Watercraft&>(*parked.vehicle);
        auto& engine = Assets::Instance().getSound("Engine");
        const auto at = [&] { return glm::vec2(b.position().x, b.position().z); };
        const float room = c->m_seaLevel - c->heightAt(at().x, at().y);
        printf("  %.0f m from where it should be, in %.2f m of water\n", glm::distance(at(), shore), room);
        ck("it stands in shallow water", room > .5f && room < 1.2f);
        player.pos = {at().x - 3, c->heightAt(at().x - 3, at().y) + .1f, at().y};
        g.wait(3);

        const auto solid = [&](glm::vec3 place)
        {
            bool touches = false;
            c->m_collision.forEachPropContact(place, .3f, [&](const glm::vec3&, float, float) { touches = true; });
            return touches;
        };
        float low = 1e9f, high = -1e9f;
        const glm::vec2 moored = at();
        for (sf::Clock k; k.getElapsedTime().asSeconds() < 5;)
            g.run(1), low = std::min(low, b.position().y), high = std::max(high, b.position().y);
        printf("  bobs between %.2f and %.2f, drifted %.2f m\n", low - c->m_seaLevel, high - c->m_seaLevel, glm::distance(moored, at()));
        ck("it bobs, but stays there", high - low > .01f && high - low < 1.5f && glm::distance(moored, at()) < 1.5f);
        ck("and is solid", parked.isSolid && solid(b.position() + glm::vec3(0, .2f, 0)));

        // Which way is the open sea?
        glm::vec2 out(0);
        float deepest = 0;
        for (int i = 0; i < 64; i++)
        {
            const glm::vec2 way(std::cos(i * .0982f), std::sin(i * .0982f));
            float depth = 0;
            for (int m = 10; m <= 200; m += 10) depth += std::clamp(c->m_seaLevel - c->heightAt(at().x + way.x * m, at().y + way.y * m), -20.f, 4.5f);
            if (depth > deepest) deepest = depth, out = way;
        }
        ck("there is open sea ahead", deepest > 40);
        const auto rider = [&]() -> sf::Vector3f { return E.getTransform(c->m_played->m_character).pos; };
        const auto isUnder = [&] { return c->isCameraUnderwater(); };

        const auto clearOrbs = [&]
        {
            for (auto& o : P.bodies())
                if (!c->isDirected(o.owner) && glm::distance(glm::vec2(o.position.x, o.position.z), at()) < 40) o.position.x -= 200, o.position.y = c->heightAt(o.position.x, o.position.z) + o.radius + 1;
        };
        for (int kind = 0; kind < 3; kind++)
        {
            clearOrbs();
            c->becomeCharacter(kind);
            g.wait(.5f);
            const glm::vec2 beside = at() + Heading::rotated(b.heading(), -1.5708f) * 1.9f;
            auto& o = P.bodies()[E.getOrb(c->m_played->m_character).body];
            o.position = {beside.x, std::max(c->heightAt(beside.x, beside.y), c->m_seaLevel - .4f) + o.radius, beside.y};
            o.velocity = {0, 0, 0};
            c->m_played->m_characterControl.reset(glm::normalize(at() - beside));
            g.wait(.4f);
            if (kind == 0) c->m_played->m_followCamera.style = 1, g.wait(1.2f), g.snap("watercraft_beside"), c->m_played->m_followCamera.style = 0;
            g.act(InputAction::Interact), in.interact = false;
            ck("gets in when it is close", c->m_ride->m_riding == Ride::Riding::Entering);
            g.wait(.35f);
            ck("the canopy opens first", b.opening() > .5f);
            g.wait(2);
            const auto seat = b.onBody(b.build().seat);
            const float radius = E.getOrb(c->m_played->m_character).radius;
            ck("sits in the seat with the canopy closed", c->m_ride->m_riding == Ride::Riding::Seated && b.opening() == 0 &&
                                                              std::abs(rider().y - seat.y - radius) < .1f && std::hypot(rider().x - seat.x, rider().z - seat.z) < .2f);
            ck("its engine runs", engine.getStatus() == sf::Sound::Status::Playing);
            ck("the camera is in the cockpit", c->m_ride->m_inCockpit == 1);
            if (kind == 0) g.snap("watercraft_cockpit");

            // Out to sea. The heading is set, as steering is up to the rules test
            b.m_yaw = std::atan2(-out.x, -out.y);
            c->m_ride->m_lookingTo = out;
            clearOrbs();
            const glm::vec2 from = at();
            in.forward = true;
            float fastest = 0;
            for (sf::Clock k; k.getElapsedTime().asSeconds() < 6;) g.run(1), fastest = std::max(fastest, glm::length(b.velocity()));
            printf("  went %.1f m, up to %.1f m/s, water is %.1f m deep there\n", glm::distance(from, at()), fastest, c->m_seaLevel - c->heightAt(at().x, at().y));
            ck("drives out to sea", glm::distance(from, at()) > 30 && fastest > 8 && fastest < 25);
            ck("leaves a wake", c->m_splashes->ringCount() > 10);
            ck("the player goes along", glm::distance(glm::vec3(player.pos.x, player.pos.y, player.pos.z), b.position()) < .01f);
            if (kind == 0)
            {
                g.snap("watercraft_sea");
                g.act(InputAction::SwitchView);
                c->m_played->m_followCamera.style = 1;
                in.right = true;
                g.wait(1.6f);
                g.snap("watercraft_behind");
                in.right = false;
                g.act(InputAction::SwitchView);
                g.wait(1);
            }

            in.crouch = true;
            g.wait(3.5f);
            printf("  %.2f m deep, air %.0f s\n", b.depth(), b.air());
            ck("C dives", b.depth() > 1.4f && isUnder() && b.air() < 19);
            if (kind == 0)
            {
                g.snap("watercraft_diving");
                g.act(InputAction::SwitchView);
                c->m_played->m_followCamera.style = 0;
                g.wait(1.6f);
                const auto eye = E.getTransform(c->m_camera).pos;
                printf("  camera %.1f m from the boat, %.1f m below the sea\n", glm::distance(glm::vec3(eye.x, eye.y, eye.z), b.position()), c->m_seaLevel - eye.y);
                ck("the camera behind dives along", isUnder() && glm::distance(glm::vec3(eye.x, eye.y, eye.z), b.position()) < 8);
                g.snap("watercraft_diving_behind");
                g.act(InputAction::SwitchView);
                g.wait(1);
            }
            in.crouch = false;
            in.jump = true;
            float highest = -9;
            bool stays = true;
            bool shown = kind != 0;
            for (sf::Clock k; k.getElapsedTime().asSeconds() < 2.5f;)
            {
                g.run(1);
                highest = std::max(highest, b.position().y - c->m_seaLevel);
                if (highest > 1 && k.getElapsedTime().asSeconds() > 1.3f) stays &= c->m_ride->m_cameraUnder == 0;
                if (!shown && b.position().y - c->m_seaLevel > 1) g.act(InputAction::SwitchView), c->m_ride->m_inCockpit = 0, c->m_played->m_followCamera.style = 1, g.run(3), g.snap("watercraft_leap"), g.act(InputAction::SwitchView), shown = true;
            }
            in.jump = in.forward = false;
            printf("  leapt %.2f m\n", highest);
            ck("Space leaps out of the water", highest > .7f && highest < 5);
            ck("the camera behind stays up when it plunges back in", stays);
            c->m_played->m_followCamera.style = 0;
            g.wait(1.5f); // Until it floats again
            ck("the camera comes up with it", !isUnder() && c->m_ride->m_cameraUnder == 0);

            g.act(InputAction::Interact), in.interact = false;
            for (sf::Clock k; c->m_ride->m_riding != Ride::Riding::No && k.getElapsedTime().asSeconds() < 10;) g.run(1);
            g.wait(.8f);
            const auto place = rider();
            const float away = std::hypot(place.x - at().x, place.z - at().y);
            printf("  got out %.2f m from it, %.2f m above the sea\n", away, place.y - c->m_seaLevel);
            ck("gets out into the water beside it", c->m_ride->m_riding == Ride::Riding::No && E.getOrb(c->m_played->m_character).body >= 0 && away > 1 && away < 4.5f &&
                                                        std::abs(place.y - c->m_seaLevel) < 1.6f);
            ck("its engine stops", engine.getStatus() != sf::Sound::Status::Playing);
            ck("the boat floats on, and is solid again", parked.isSolid && std::abs(b.depth()) < .4f);
        }

        // Nothing of the sea may show inside the cabin, which is lower than the waves
        c->m_ride->useVehicle();
        c->m_gameTimeOfDay = 23;
        g.wait(1.5f);
        g.snap("watercraft_night");
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
