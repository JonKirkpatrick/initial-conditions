/**
 * @file Orbiting.cpp
 * @brief The controls of the game as it comes: the player turns the camera, and the character goes where they push.
 *
 * The first argument is the part to run: land or water.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};

int main(int, char** arguments)
{
    const std::string part = arguments[1];
    {
        TestGame g;
        g.m_bindings.feel.orbits = true;
        PadState pad;
        g.m_readPad = [&] { return pad; };
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& P = c->m_orbs->m_orbPhysics;
        auto& in = E.getInput(c->m_player);
        const auto self = [&]() -> OrbBody& { return P.bodies()[E.getOrb(c->m_played->m_character).body]; };
        const auto& control = c->m_played->m_characterControl;
        auto& camera = c->m_played->m_followCamera;
        const auto tap = [&](PadButton button) { pad.set(button, true), g.run(2), pad.set(button, false), g.run(2); };
        const auto speed = [&] { return std::hypot(self().velocity.x, self().velocity.z); };
        const auto clear = [&] // Nobody to bump into
        {
            for (auto& o : P.bodies())
                if (!c->isDirected(o.owner) && glm::distance(o.position, self().position) < 40) o.position.x += 200, o.position.y = c->heightAt(o.position.x, o.position.z) + o.radius + 1;
        };
        c->m_weather.changesByItself = false;
        c->becomeCharacter(0);
        g.wait(1);

        if (part == "land")
        {
            clear();
            g.snap("orbit_start"), g.run(3);
            const float usualDrift = std::exchange(camera.drift, 0.f); // Later
            // The camera goes round, and the character does not
            glm::vec2 seen = camera.ahead(), faced = control.heading();
            pad.right = {1, 0}, g.wait(.5f), pad.right = {}, g.wait(.4f);
            const float round = Heading::angleTo(seen, camera.ahead());
            printf("  the stick takes the camera round by %.2f\n", round);
            ck("the right stick takes the camera round", round > .9f && round < 1.9f);
            ck("and leaves the character alone", std::abs(Heading::angleTo(faced, control.heading())) < .01f);
            seen = camera.ahead();
            for (int i = 0; i < 30; i++) in.mouseDelta = {-10, 0}, g.run(1);
            g.wait(.4f);
            printf("  the mouse by %.2f\n", Heading::angleTo(seen, camera.ahead()));
            ck("so does the mouse, as far as it is moved", std::abs(Heading::angleTo(seen, camera.ahead()) + .6f) < .05f);
            seen = camera.ahead();
            g.wait(1);
            ck("and there it stays", std::abs(Heading::angleTo(seen, camera.ahead())) < .01f);

            // Goes where it is pushed, as the camera sees it
            struct Way { const char* name; sf::Vector2f stick; float angle; };
            for (const Way& way : {Way{"ahead", {0, -1}, 0}, Way{"to the right", {1, 0}, 1.571f}, Way{"to the camera", {0, 1}, 3.142f}, Way{"to the left", {-1, 0}, -1.571f}})
            {
                seen = camera.ahead();
                pad.left = way.stick, g.wait(.7f);
                const glm::vec2 goes = glm::normalize(glm::vec2(self().velocity.x, self().velocity.z));
                const float off = std::remainder(Heading::angleTo(seen, goes) - way.angle, 6.2832f), looks = Heading::angleTo(goes, control.heading());
                printf("  %s: off by %.2f, faces %.2f away, at %.1f m/s\n", way.name, off, looks, speed());
                ck((std::string("goes ") + way.name).c_str(), std::abs(off) < .2f && speed() > 3);
                ck("and faces that way", std::abs(looks) < .2f);
                ck("while the camera keeps its side", std::abs(Heading::angleTo(seen, camera.ahead())) < .01f);
                if (way.angle == 1.571f) g.snap("orbit_right");
                pad.left = {}, g.wait(.4f);
            }
            clear();

            // Running
            pad.left = {0, -1}, g.wait(.8f);
            const float usual = speed();
            tap(PadButton::LeftClick), g.wait(.7f);
            const float quick = speed();
            ck("pressing the left stick runs", in.keepsRunning && quick > 1.2f * usual);
            g.snap("orbit_running");
            pad.left = {0, 1}, g.wait(.4f);
            ck("also when it turns round", in.keepsRunning);
            pad.left = {}, g.wait(.4f);
            ck("until it stands still", !in.keepsRunning);
            pad.left = {0, -1}, tap(PadButton::LeftClick), tap(PadButton::LeftClick);
            ck("or it is pressed again", !in.keepsRunning);
            pad.gas = 1, g.wait(.8f);
            printf("  goes at %.1f, runs at %.1f and %.1f m/s\n", usual, quick, speed());
            ck("the trigger runs as well", speed() > 1.2f * usual);
            pad = {}, g.wait(.6f);

            pad.set(PadButton::B, true), g.wait(.4f);
            ck("B crouches", control.isCrouching());
            const bool far = camera.scale == 1;
            camera.zoom(12), g.wait(1), g.snap("orbit_crouching");
            pad.left = {0, -1}, g.wait(.6f);
            ck("and creeps along", speed() > .5f && speed() < .6f * usual);
            g.snap("orbit_creeping");
            pad = {}, camera.scale = 1, g.wait(1.5f);
            ck("until it is let go", far && !control.isCrouching());

            // The camera
            const float away = camera.m_reach;
            pad.set(PadButton::LeftTrigger, true), g.wait(1);
            printf("  camera at %.1f m, looking closer at %.1f m\n", away, camera.m_reach);
            ck("the left trigger looks closer", camera.m_reach < .6f * away);
            g.snap("orbit_focus");
            pad = {}, g.wait(2.5f);
            ck("and goes back", camera.m_reach > .85f * away);
            pad.right = {1, 0}, g.wait(.6f), pad = {}, g.wait(.3f);
            const float before = std::abs(Heading::angleTo(control.heading(), camera.ahead()));
            tap(PadButton::RightClick), g.wait(1.5f);
            printf("  behind the character: %.2f, and then %.2f\n", before, Heading::angleTo(control.heading(), camera.ahead()));
            ck("pressing the right stick goes behind the character", before > .4f && std::abs(Heading::angleTo(control.heading(), camera.ahead())) < .03f);

            // By itself
            clear();
            camera.drift = usualDrift;
            pad.right = {1, 0}, g.wait(.5f), pad = {}, g.wait(1.5f);
            seen = camera.ahead();
            g.wait(1);
            ck("it stays put while nobody goes anywhere", std::abs(Heading::angleTo(seen, camera.ahead())) < .01f);
            seen = camera.ahead();
            pad.left = {1, 0}, camera.m_sinceRound = 0, g.wait(.5f);
            const float early = std::abs(Heading::angleTo(seen, camera.ahead()));
            g.wait(2.5f);
            const float later = Heading::angleTo(seen, camera.ahead());
            printf("  going to the right it drifts by %.2f, and then %.2f\n", early, later);
            ck("drifts after a while, the way one goes", early < .02f && later > .3f && later < 1.4f);
            pad = {}, g.wait(1);
            seen = camera.ahead();
            pad.left = {0, 1}, g.wait(1.5f), pad = {};
            printf("  coming towards it, by %.2f\n", Heading::angleTo(seen, camera.ahead()));
            ck("but does not swing about when one comes towards it", std::abs(Heading::angleTo(seen, camera.ahead())) < .25f);
            pad = {}, g.wait(1);
            camera.drift = 0;

            // Who, and what they can do
            for (const PadButton button : {PadButton::X, PadButton::RB})
            {
                pad.set(button, true), g.wait(.3f);
                ck("X and RB roll", control.isRolling());
                pad = {}, g.wait(1);
            }
            pad.right = {-1, 0}, g.wait(.4f), pad = {}, g.wait(.4f);
            seen = camera.ahead();
            const auto place = self().position;
            tap(PadButton::LB), g.wait(.5f);
            ck("LB plays on as the next one", c->m_played->kind() == 1 && c->m_played->playsCharacter());
            ck("in the same spot, seen from the same side", glm::distance(place, self().position) < .5 && std::abs(Heading::angleTo(seen, camera.ahead())) < .01f);
            pad.set(PadButton::X, true), g.wait(.3f);
            ck("X puts Tomo on his cap", control.isOnCap());
            pad = {}, g.wait(1.5f);
            tap(PadButton::LB), tap(PadButton::LB), g.wait(.3f);
            ck("and round again", c->m_played->kind() == 0);

            // Climbing in while a button is held that does something else there
            const glm::vec2 here(self().position.x + 8, self().position.z);
            ck("there is room for a buggy", c->m_vehicles->addVehicle("Buggy", here, {0, 1}));
            Vehicle& v = *c->m_vehicles->m_vehicles.back().vehicle;
            g.wait(1);
            {
                const glm::vec3 at = v.position();
                const glm::vec2 beside(at.x + v.build().radius + .9f, at.z);
                self().position = {beside.x, c->heightAt(beside.x, beside.y) + self().radius + .05, beside.y}, self().velocity = {0, 0, 0};
                c->m_played->m_characterControl.reset({-1, 0});
                g.wait(.4f);
                pad.set(PadButton::LeftTrigger, true), pad.brake = 1, g.run(3);
                tap(PadButton::Y);
                ck("Y climbs in", c->m_ride->isRiding());
                pad = {}, g.wait(2.5f);
                ck("and nothing stays pressed", !in.focus && !camera.focuses && c->m_ride->isSeated());
                const bool inside = c->m_ride->m_fromCockpit;
                tap(PadButton::X);
                ck("X looks from the cockpit or from behind", c->m_ride->m_fromCockpit != inside && !in.special);
                pad.gas = 1, g.wait(1.5f), pad = {};
                ck("and it drives", glm::length(v.velocity()) > 2);
                tap(PadButton::Y), g.wait(4);
                ck("Y climbs out", !c->m_ride->isRiding() && camera.orbits);
            }
        }

        if (part == "water")
        {
            // Deep water
            c->leaveCharacter();
            auto& player = E.getTransform(c->m_player);
            player.pos = {player.pos.x + 1440, 20, player.pos.z - 1410}; // A shore
            glm::vec3 at(player.pos.x, 0, player.pos.z);
            g.wait(2);
            bool found = false;
            const glm::vec3 home = at;
            float deepest = 0;
            for (float away = 20; away < 900 && !found; away += 10)
                for (int i = 0; i < 24 && !found; i++)
                {
                    const float x = home.x + away * std::cos(i * .2618f), z = home.z + away * std::sin(i * .2618f);
                    if (!c->m_land->isLoaded(x, z)) continue;
                    deepest = std::max(deepest, c->m_seaLevel - c->heightAt(x, z));
                    if (deepest > 9) at = {x, 0, z}, found = true;
                }
            printf("  %.1f m deep, at %.0f %.0f, from %.0f %.0f\n", deepest, at.x, at.z, home.x, home.z);
            ck("there is deep water", found);
            player.pos = {at.x, c->m_seaLevel, at.z};
            c->becomeCharacter(0), g.wait(1);
            self().position = {at.x, c->m_seaLevel + .5, at.z}, self().velocity = {0, 0, 0};
            g.wait(3);
            clear();
            const auto depth = [&] { return c->m_land->seaAt(float(self().position.x), float(self().position.z)).height - float(self().position.y); };
            ck("swims", control.isSwimming() && !control.isDiving());
            pad.left = {0, -1}, g.wait(1.5f);
            const float usual = speed();
            pad.gas = 1, g.wait(1);
            printf("  swims at %.1f, and in a hurry at %.1f m/s\n", usual, speed());
            ck("the trigger swims faster", speed() > 1.2f * usual);
            pad = {};
            pad.set(PadButton::B, true), g.wait(2);
            pad = {}, g.wait(1);
            const float down = depth();
            printf("  B dives to %.1f m\n", down);
            ck("B dives", down > 2 && control.isDiving());
            const auto eye = E.getTransform(c->m_camera).pos;
            ck("and the camera goes below as well", c->isCameraUnderwater());
            printf("  camera %.1f m below the surface\n", c->m_land->seaAt(eye.x, eye.z).height - eye.y);
            g.snap("orbit_diving");
            const glm::vec2 seen = camera.ahead();
            pad.left = {1, 0}, g.wait(1.5f);
            const glm::vec2 goes(self().velocity.x, self().velocity.z);
            ck("swims where it is pushed", std::abs(Heading::angleTo(seen, glm::normalize(goes)) - 1.571f) < .3f && glm::length(goes) > 1.2f);
            ck("at the same depth", std::abs(depth() - down) < .6f);
            g.snap("orbit_diving_right");
            pad = {}, pad.set(PadButton::A, true), g.wait(3.5f), pad = {}, g.wait(2);
            ck("A comes up", depth() < .5f && !control.isDiving() && control.isSwimming());
            ck("with the camera", !c->isCameraUnderwater());
            const float rest = float(self().position.y);
            pad.set(PadButton::A, true);
            float highest = 0;
            for (sf::Clock k; k.getElapsedTime().asSeconds() < .7f;) g.run(1), highest = std::max(highest, float(self().position.y) - rest);
            ck("and then jumps out of the water", highest > .4f);
        }
    }
    ck("no OpenGL errors", glErrs == 0);
    return failures != 0;
}
