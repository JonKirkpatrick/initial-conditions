/**
 * @file Controller.cpp
 * @brief Playing the real game with a pretended controller: menus, on foot, and in every vehicle.
 *
 * The first argument is the part to run: menus, moving, driving or flying.
 */

#include "Harness.h"
#include "scenes/Scene_Menu.h"
#include <filesystem>
#include <fstream>

const sf::Vector2u testWindow{1280, 720};
using Riding = Ride::Riding;

int main(int, char** arguments)
{
    const std::string part = arguments[1];
    {
        ck("a stick at rest is exactly 0", Gamepad::withoutRest({.1f, -.1f}) == sf::Vector2f());
        ck("and at the rim 1", std::abs(Gamepad::withoutRest({0, -1}).y + 1) < .001f && Gamepad::withoutRest({1, 1}).length() < 1.001f);

        TestGame g;
        PadState pad;
        g.m_readPad = [&] { return pad; };
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& P = c->m_orbs->m_orbPhysics;
        auto& in = E.getInput(c->m_player);
        auto& player = E.getTransform(c->m_player);
        const auto tap = [&](PadButton button) { pad.set(button, true), g.run(2), pad.set(button, false), g.run(2); };
        const auto self = [&]() -> OrbBody& { return P.bodies()[E.getOrb(c->m_played->m_character).body]; };
        const auto flat = [](auto v) { return glm::vec2(v.x, v.z); };

        if (part == "menus")
        {
            const auto camp = g.currentScene();
            tap(PadButton::Menu);
            auto menu = std::dynamic_pointer_cast<Scene_Menu>(g.currentScene());
            ck("Menu goes to the menu", menu != nullptr);
            tap(PadButton::StickDown);
            ck("the stick goes down one line", menu->m_selectedMenuIndex == 1);
            tap(PadButton::PadUp);
            ck("the cross goes up one", menu->m_selectedMenuIndex == 0);
            tap(PadButton::Menu);
            ck("Menu goes back to the same game", g.currentScene() == camp && g.isRunning());

            {
                std::ifstream from("open_world.txt");
                std::ofstream to("choose_with_pad.txt");
                for (std::string line; std::getline(from, line);)
                    if (!line.starts_with("Fancies")) to << line << "\n";
                to << "Character choose\n";
            }
            g.changeScene("CAMP", std::make_shared<Scene_IC_Camp>(g, "choose_with_pad.txt"), false, true);
            auto s = std::dynamic_pointer_cast<Scene_IC_Camp>(g.currentScene());
            g.wait(3);
            ck("choosing has begun", s->m_select && s->m_select->hasBegun());
            const auto light = s->m_headlightState;
            tap(PadButton::StickRight);
            ck("the stick goes to the right", s->m_select->chosen() == 2);
            tap(PadButton::PadLeft), tap(PadButton::PadLeft);
            ck("the cross goes to the left", s->m_select->chosen() == 0);
            pad.left = {1, 0};
            g.run(3);
            ck("nobody walks off meanwhile", s->m_entityManager.getInput(s->m_player).stick == sf::Vector2f());
            pad.left = {};
            tap(PadButton::A);
            for (sf::Clock k; s->m_select && k.getElapsedTime().asSeconds() < 10;) g.run(1);
            ck("A picks one, and the game starts", !s->m_select && s->m_played->m_playsCharacter && s->m_headlightState == light);
        }

        if (part == "moving")
        {
            const auto start = player.pos;
            c->becomeCharacter(0); // Who rolls
            g.wait(1.5f);
            const auto heading = [&] { return c->m_played->m_characterControl.heading(); };
            bool rolls = false;
            const auto pace = [&](sf::Vector2f stick, float gas)
            {
                pad.left = stick, pad.gas = gas;
                g.wait(.7f);
                const glm::vec2 from = flat(self().position);
                g.wait(1);
                const float way = glm::dot(flat(self().position) - from, heading());
                rolls = c->m_played->m_characterControl.m_isRolling;
                pad = {};
                g.wait(.8f);
                return way;
            };
            const float full = pace({0, -1}, 0), gentle = pace({0, -.4f}, 0), back = pace({0, 1}, 0);
            const bool hopped = !rolls;
            const float ran = pace({0, -1}, 1);
            const bool upright = !rolls;
            pad.set(PadButton::X, true);
            pace({0, -1}, 0);
            printf("  goes %.1f, gently %.1f, back %.1f, runs %.1f m\n", full, gentle, back, ran);
            ck("the stick hops ahead", full > 2);
            ck("a gentle push goes slower", gentle > .2f && gentle < .7f * full);
            ck("and back", back < -1.5f);
            ck("the trigger runs", hopped && upright && ran > 1.25f * full);
            ck("X rolls", rolls);

            glm::vec2 before = heading();
            const auto turn = [&](float x) { pad.left = {x, 0}; g.wait(.4f); pad.left = {}; g.run(2); const float a = Heading::angleTo(before, heading()); before = heading(); return a; };
            const float quick = turn(1), slow = turn(-.5f);
            printf("  turns %.2f and %.2f\n", quick, slow);
            ck("the left stick turns to the right", quick > .8f && quick < 1.5f);
            ck("and half of it turns gently the other way", slow < -.1f && slow > -.45f);
            const auto sideways = [&](PadState with)
            {
                const glm::vec2 ahead = heading(), right(-ahead.y, ahead.x), from = flat(self().position);
                pad = with, g.wait(1), pad = {};
                const glm::vec2 way = flat(self().position) - from;
                const float turned = Heading::angleTo(ahead, heading());
                g.wait(.8f);
                before = heading();
                return glm::vec2(glm::dot(way, right), turned);
            };
            PadState push, corner;
            push.right = {1, 0}, corner.left = {.7071f, -.7071f};
            const auto stepped = sideways(push);
            ck("the right stick hops to the side without turning", stepped.x > 2 && std::abs(stepped.y) < .05f);
            pad = corner, g.run(3);
            ck("in a corner it goes all the way ahead, and turns", in.stick.y > .99f && in.stick.x == 0 && in.look.x > 1);
            pad = {}, g.wait(.8f);
            g.m_bindings.feel.leftTurns = false;
            const auto swapped = sideways(push);
            push.left = {1, 0}, push.right = {};
            const auto other = sideways(push);
            ck("or the other way round, as chosen", swapped.y > 1.5f && other.x > 2 && std::abs(other.y) < .05f);
            g.m_bindings.feel.leftTurns = true;
            const float tilt = c->m_played->m_followCamera.m_tiltGoal;
            pad.right = {0, -1}, g.wait(.2f), pad.right = {};
            ck("up sinks the camera", c->m_played->m_followCamera.m_tiltGoal > tilt);
            const float scale = c->m_played->m_followCamera.scale;
            tap(PadButton::PadUp);
            ck("the cross zooms in", c->m_played->m_followCamera.scale < scale);
            tap(PadButton::PadDown);
            ck("and out", std::abs(c->m_played->m_followCamera.scale - scale) < .001f);
            const auto light = c->m_headlightState;
            tap(PadButton::PadRight);
            ck("and works the headlamp", c->m_headlightState != light);
            tap(PadButton::View);
            ck("View makes the map large", c->m_isMapLarge);
            tap(PadButton::View);
            ck("and small again", !c->m_isMapLarge);

            // A photo, with the numbers of the frame it shows
            std::filesystem::remove_all("photos");
            tap(PadButton::PadLeft);
            const auto stamp = PhotoCamera::stamp({ {1, 2, 3}, {4.04f, -5, 6}, {0, -.6f, .8f} });
            ck("a photo says where it was taken", stamp.size() == 2 && stamp[0] == "Player  X 1.0  Y 2.0  Z 3.0" && stamp[1] == "Camera  X 4.0  Y -5.0  Z 6.0   Forward  0.000  -0.600  0.800");
            tap(PadButton::PadLeft); // Perhaps before the first one is saved
            for (sf::Clock k; (c->m_photos.m_saving.valid() || c->m_photos.m_isPressed) && k.getElapsedTime().asSeconds() < 10;) g.run(1);
            std::vector<std::filesystem::path> photos;
            for (const auto& entry : std::filesystem::directory_iterator("photos"))
                if (entry.path().extension() == ".png") photos.push_back(entry.path());
            sf::Image photo;
            ck("the cross takes photos, each with a name of its own", photos.size() == 2 && photo.loadFromFile(photos[0]) && photo.getSize() == testWindow);
            std::ifstream list("photos/photos.txt");
            int listed = 0;
            for (std::string line; std::getline(list, line);) listed += line.starts_with("    Camera");
            ck("and lists them", listed == 2);
            ck("and says so for a moment", c->m_photos.m_shows && c->m_photos.m_isSaved);
            if (!photos.empty()) std::filesystem::copy_file(photos[0], "../pictures/controller_photo.png", std::filesystem::copy_options::overwrite_existing);
            g.snap("controller_photo_saved");
            g.wait(3);
            ck("and then no more", !c->m_photos.m_shows);

            g.wait(.5f);
            for (auto& o : c->m_orbs->m_orbPhysics.bodies()) // None to bump into
                if (!c->isDirected(o.owner) && glm::distance(o.position, self().position) < 12) o.position.x += 60, o.position.y = c->heightAt(o.position.x, o.position.z) + o.radius + 1;
            pad.set(PadButton::A, true);
            float highest = 0;
            const double low = self().position.y;
            for (sf::Clock k; k.getElapsedTime().asSeconds() < .6f;) g.run(1), highest = std::max(highest, float(self().position.y - low));
            pad = {}, g.wait(1);
            printf("  jumps %.2f m\n", highest);
            ck("A jumps", highest > .8f);

            g.act(InputAction::SwitchView);
            ck("V switches to walking on foot", !c->m_played->m_playsCharacter);
            player.pos = start; // There may be a tree in the way elsewhere
            g.wait(1);
            const auto ahead = [&] { const glm::vec3 a = player.orientation() * glm::vec3(0, 0, -1); return glm::normalize(glm::vec2(a.x, a.z)); };
            const auto walk = [&](sf::Vector2f stick, float gas)
            {
                pad.left = {0, stick.y}, pad.right = {stick.x, 0}, pad.gas = gas;
                g.run(5);
                const glm::vec2 from = flat(player.pos);
                sf::Clock k;
                g.wait(.7f);
                const glm::vec2 way = (flat(player.pos) - from) / k.getElapsedTime().asSeconds();
                pad = {};
                g.wait(.2f);
                return glm::vec2(way.x * -ahead().y + way.y * ahead().x, glm::dot(way, ahead()));
            };
            const auto walks = walk({0, -1}, 0), creeps = walk({0, -.4f}, 0), aside = walk({1, 0}, 0), runs = walk({0, 1}, 1);
            printf("  walks %.2f, gently %.2f, aside %.2f, runs back %.2f m/s\n", walks.y, creeps.y, aside.x, runs.y);
            ck("walks ahead", walks.y > .5f);
            ck("creeps", creeps.y > .25f * walks.y && creeps.y < .6f * walks.y);
            ck("steps to the right", aside.x > .5f * walks.y);
            ck("runs with the trigger", -runs.y > 1.8f * walks.y);
            const glm::vec3 looked = player.orientation() * glm::vec3(0, 0, -1);
            pad.right = {0, -1}, g.wait(.2f), pad.right = {};
            ck("up looks up", (player.orientation() * glm::vec3(0, 0, -1)).y > looked.y + .1f);
            pad.set(PadButton::B, true), g.wait(.2f);
            ck("B crouches", E.getPhysics(c->m_player).isCrouching);
            pad = {}, g.wait(.2f);
            ck("until it is let go", !E.getPhysics(c->m_player).isCrouching);

            in.forward = true;
            g.run(5);
            const glm::vec2 from = flat(player.pos);
            g.wait(.5f);
            in.forward = false;
            ck("the keys still work", glm::dot(flat(player.pos) - from, ahead()) > .3f);
        }

        if (part == "driving" || part == "flying")
        {
            // An open, level place, with nobody in the way
            const glm::vec2 start = flat(player.pos);
            const auto isOpen = [&](glm::vec2 at)
            {
                if (c->heightAt(at.x, at.y) < c->m_seaLevel + 3) return false;
                for (int i = -10; i < 60; i += 3)
                    for (int j = -8; j <= 8; j += 2)
                    {
                        const glm::vec3 p(at.x + j, c->heightAt(at.x + j, at.y + i) + .7f, at.y + i);
                        bool touches = c->normalAt(p.x, p.z).y < .96f;
                        c->m_collision.forEachPropContact(p, .3f, [&](const glm::vec3&, float, float) { touches = true; });
                        if (touches) return false;
                    }
                return true;
            };
            g.wait(1);
            glm::vec2 at = start;
            for (int ring = 1; ring < 40 && !isOpen(at); ring++)
                for (int i = 0; i < 16 && !isOpen(at); i++) at = start + ring * 12.f * glm::vec2(std::cos(i * .3927f), std::sin(i * .3927f));
            ck("there is an open place", isOpen(at));

            std::vector<const char*> kinds = {"Biplane"};
            if (part == "driving") kinds = {"Buggy", "Walker", "Watercraft"};
            for (const char* kind : kinds)
            {
                const std::string name = kind;
                for (auto& o : P.bodies())
                    if (!c->isDirected(o.owner) && glm::distance(flat(o.position), at) < 90) o.position.x += 200, o.position.y = c->heightAt(o.position.x, o.position.z) + o.radius + 1;
                if (name == "Watercraft")
                {
                    at = start + glm::vec2(1440, -1410); // A shore
                    if (c->m_played->m_playsCharacter) c->leaveCharacter();
                    player.pos = {at.x, 20, at.y};
                    g.wait(2);
                }
                ck((name + " has room").c_str(), c->m_vehicles->addVehicle(kind, at, {0, 1}));
                auto& v = *c->m_vehicles->m_vehicles.back().vehicle;
                if (!c->m_played->m_playsCharacter) c->becomeCharacter(0);
                g.wait(.4f);
                const glm::vec2 beside = at + glm::vec2(v.build().radius + .9f, 0);
                self().position = {beside.x, c->heightAt(beside.x, beside.y) + self().radius + .05, beside.y};
                self().velocity = {0, 0, 0};
                c->m_played->m_characterControl.reset({-1, 0});
                g.wait(.4f);
                if (name == "Watercraft")
                {
                    // Sits down without wading there
                    c->m_orbs->removeOrbBody(E.getOrb(c->m_played->m_character).body);
                    c->m_ride->m_ridden = (int)c->m_vehicles->m_vehicles.size() - 1, c->m_ride->m_riding = Riding::Seated;
                    c->m_ride->m_lookingTo = v.heading(), c->m_ride->m_lookingUp = 0;
                }
                else
                {
                    tap(PadButton::Y);
                    ck("Y climbs in", c->m_ride->m_riding == Riding::Entering);
                    g.wait(1.8f);
                }
                ck("and sits down", c->m_ride->m_riding == Riding::Seated);
                if (c->m_ride->m_riding != Riding::Seated) continue;

                const glm::vec2 ahead = v.heading();
                const glm::vec3 from = v.position();
                const auto gone = [&] { return glm::dot(flat(v.position()) - flat(from), ahead); };
                if (name == "Walker")
                {
                    pad.left = {0, -1}, g.wait(1.5f);
                    const float walked = gone();
                    pad.gas = 1, g.wait(1.5f);
                    const float ran = gone() - walked;
                    printf("  walks %.1f m, runs %.1f m\n", walked, ran);
                    ck("the stick walks it", walked > 1);
                    ck("the trigger runs", ran > 1.3f * walked);
                    pad = {};
                    pad.right = {1, 0}, g.wait(.5f), pad = {}, g.wait(.8f);
                    ck("it turns to where one looks", Heading::angleTo(ahead, v.heading()) > .5f);
                }
                else if (name == "Buggy")
                {
                    pad.left = {0, -1}, g.wait(.5f);
                    ck("the stick alone does not drive it", std::abs(gone()) < .3f);
                    pad = {}, pad.gas = .4f, g.wait(1);
                    const float gentle = glm::length(v.velocity());
                    pad.gas = 1, g.wait(1);
                    const float hard = glm::length(v.velocity());
                    printf("  %.1f and then %.1f m/s\n", gentle, hard);
                    ck("the trigger does, gently", gone() > .5f && gentle < .6f * hard);
                    pad.left = {.7f, 0}, g.wait(.5f);
                    ck("the stick steers to the right", Heading::angleTo(ahead, v.heading()) > .1f);
                    pad = {}, pad.brake = 1, g.wait(3);
                    ck("the other brakes, and backs up", glm::dot(flat(v.velocity()), v.heading()) < -.5f);
                }
                else if (name == "Watercraft")
                {
                    pad.brake = 1, g.wait(1.5f);
                    const float astern = glm::dot(flat(v.velocity()), v.heading());
                    pad = {}, pad.gas = 1, g.wait(2);
                    const float onwards = glm::dot(flat(v.velocity()), v.heading());
                    printf("  %.1f and %.1f m/s\n", astern, onwards);
                    ck("the triggers go astern and ahead", astern < -.3f && onwards > 1);
                    pad.set(PadButton::B, true), g.run(2);
                    ck("B asks it to dive", in.crouch);
                    pad = {}, g.run(2);
                    ck("until it is let go", !in.crouch);
                }
                else
                {
                    auto& b = static_cast<Biplane&>(v);
                    const auto above = [&] { return b.position().y - c->heightAt(b.position().x, b.position().z); };
                    pad.gas = 1;
                    for (sf::Clock k; above() < 12 && k.getElapsedTime().asSeconds() < 12;) g.run(1);
                    ck("the trigger takes off", above() >= 12);
                    pad = {}, g.wait(.5f);
                    ck("the throttle stays", b.m_throttle > .95f);
                    b.m_centre.y += 60; // Clear of the hills
                    g.wait(.3f);
                    ck("the controller flies it", c->m_ride->m_fliesByHand);
                    pad.left = {0, 1}, g.wait(.7f), pad = {};
                    const float raised = b.pitch(), height = b.position().y;
                    g.wait(1);
                    printf("  pulled up to %.2f, climbed %.1f m\n", raised, b.position().y - height);
                    ck("pulling the left stick back climbs", raised > .3f && b.position().y > height + 4);
                    g.m_bindings.feel.pullsUp = false;
                    pad.left = {0, 1}, g.wait(.6f), pad = {};
                    ck("and dives when that is switched off", b.pitch() < raised - .3f);
                    g.m_bindings.feel.pullsUp = true;
                    const auto level = [&] { b.m_pitch = b.m_roll = b.m_pitching = b.m_rolling = b.m_yawing = b.m_ruddering = 0, b.m_velocity = glm::vec3(b.heading().x, 0, b.heading().y) * 28.f; };

                    level();
                    glm::vec2 was = b.heading();
                    pad.left = {.8f, 0}, g.wait(.4f), pad = {};
                    ck("the left stick banks it", b.roll() > .4f);
                    g.wait(1);
                    ck("and the bank turns it", Heading::angleTo(was, b.heading()) > .4f);
                    g.snap("controller_flying");

                    level();
                    was = b.heading();
                    const float gas = b.m_throttle;
                    pad.set(PadButton::LB, true), g.wait(1), pad = {}, g.run(2);
                    ck("LB is the rudder to the left, and not the throttle", Heading::angleTo(was, b.heading()) < -.2f && std::abs(b.roll()) < .25f && b.m_throttle == gas);
                    level();
                    was = b.heading();
                    pad.set(PadButton::RB, true), g.wait(1), pad = {}, g.run(2);
                    ck("and RB to the right", Heading::angleTo(was, b.heading()) > .2f && !in.rudderRight);

                    // Looking around must not steer it
                    const auto view = [&] { return E.getTransform(c->m_camera).orientation() * glm::vec3(0, 0, -1); };
                    const auto nose = [&] { return b.body().rotation * glm::vec3(0, 0, -1); };
                    for (const bool inside : {true, false})
                    {
                        const std::string from = inside ? " from the cockpit" : " from behind";
                        if (c->m_ride->m_fromCockpit != inside) tap(PadButton::X), g.wait(1.5f);
                        level(), g.wait(.5f);
                        was = b.heading();
                        const auto off = [&] { return Heading::angleTo(glm::normalize(flat(nose())), glm::normalize(flat(view()))); };
                        pad.right = {.6f, 0}, g.wait(inside ? 1.f : 2.f);
                        const float aside = off();
                        ck(("the right stick looks to the right" + from).c_str(), aside > .5f);
                        ck(("without steering" + from).c_str(), std::abs(Heading::angleTo(was, b.heading())) < .05f && std::abs(b.roll()) < .05f);
                        pad = {}, g.run(1);
                        const float soon = off();
                        g.wait(inside ? 1.5f : 4.f);
                        printf("  looked %.2f aside%s, %.2f a frame later, %.2f in the end\n", aside, from.c_str(), soon, off());
                        ck(("and drifts back" + from).c_str(), soon > .8f * aside && std::abs(off()) < .15f);
                        level();
                        pad.set(PadButton::RightClick, true), g.wait(inside ? 1.2f : 3.f);
                        ck(("R3 looks behind" + from).c_str(), glm::dot(view(), nose()) < -.8f);
                        g.snap(inside ? "controller_behind_cockpit" : "controller_behind_outside");
                        pad = {}, g.wait(inside ? 1.5f : 4.f);
                        ck(("until it is let go" + from).c_str(), glm::dot(view(), nose()) > .85f);
                    }

                    // A loop, filmed from behind and then from the cockpit
                    for (const bool inside : {false, true})
                    {
                        const std::string from = inside ? " from the cockpit" : " from behind";
                        if (c->m_ride->m_fromCockpit != inside) tap(PadButton::X), g.wait(1.5f);
                        level(), g.wait(.3f);
                        was = b.heading();
                        const auto camera = [&] { const auto p = E.getTransform(c->m_camera).pos; return glm::vec3(p.x, p.y, p.z); };
                        glm::vec3 last = camera() - b.position(), looks = view();
                        float jolt = 0, swing = 0, furthest = 0, lowest = 1;
                        bool isOver = false, isBack = false, hasPicture = false;
                        pad.left = {0, 1};
                        for (sf::Clock k; !isBack && k.getElapsedTime().asSeconds() < 7;)
                        {
                            sf::Clock frame;
                            g.run(1);
                            const float took = std::max(frame.getElapsedTime().asSeconds(), 1 / 60.f);
                            const float up = (b.body().rotation * glm::vec3(0, 1, 0)).y;
                            lowest = std::min(lowest, up), isOver |= up < -.9f, isBack = isOver && up > .95f;
                            const glm::vec3 now = camera() - b.position();
                            if (took < .04f) jolt = std::max(jolt, glm::distance(now, last) / took), swing = std::max(swing, std::acos(std::min(glm::dot(looks, view()), 1.f)) / took);
                            furthest = std::max(furthest, glm::length(now));
                            last = now, looks = view();
                            if (isOver && !hasPicture) g.snap(inside ? "controller_loop_cockpit" : "controller_loop_outside"), g.run(1), last = camera() - b.position(), looks = view(), hasPicture = true;
                        }
                        pad = {};
                        printf("  loop%s: up went to %.2f, camera moved at most %.0f m/s and %.1f rad/s, %.0f m away\n", from.c_str(), lowest, jolt, swing, furthest);
                        ck(("flies a loop" + from).c_str(), isBack && std::abs(Heading::angleTo(was, b.heading())) < .2f);
                        ck(("and the camera stays calm" + from).c_str(), swing < 4.5f && furthest < 40 && jolt < 60);
                    }

                    // The mouse takes over as soon as it moves, and the stick takes it back
                    level(), g.wait(.3f);
                    in.mouseDelta = {30, 0}, g.run(1);
                    ck("the mouse takes over", !c->m_ride->m_fliesByHand);
                    g.wait(1);
                    ck("and flies where one looks", std::abs(Heading::angleTo(b.heading(), c->m_ride->m_lookingTo)) < .2f);
                    pad.left = {.5f, 0}, g.run(2);
                    ck("until the stick moves", c->m_ride->m_fliesByHand);
                    pad = {}, pad.brake = 1, g.wait(.5f);
                    ck("the other trigger closes the throttle", b.m_throttle < .7f);
                    break;
                }
                pad = {};
                if (name == "Watercraft") break; // Out at sea now
                g.wait(1);
                tap(PadButton::Y);
                for (sf::Clock k; c->m_ride->m_riding != Riding::No && k.getElapsedTime().asSeconds() < 8;) g.run(1);
                ck("X climbs out", c->m_ride->m_riding == Riding::No);
                v.bump({200, 0, 0}, {0, 0, 0}); // Out of the way of the next
                g.wait(.5f);
            }
        }
        ck("no OpenGL errors", glErrs == 0);
    }
    printf("%d failed\n", failures);
    return failures != 0;
}
