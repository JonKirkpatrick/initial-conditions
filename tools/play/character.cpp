/**
 * @file character.cpp
 * @brief Takes pictures of a character from close by while it moves about and drives, and measures what it costs to draw.
 *
 * Its arguments are the name of the character in orb_fancy.json, and "moves", "drives" or "speed" for only one part.
 */

#include "Harness.h"
#include <algorithm>
#include <functional>
#include <vector>

const sf::Vector2u testWindow{1280, 720};
std::function<void()> photoCamera;
bool photoHidesHud = true;

int main(int count, char** arguments)
{
    const std::string name = count > 1 ? arguments[1] : "Yaro", only = count > 2 ? arguments[2] : "";
    TestGame g;
    auto c = g.camp;
    auto& E = c->m_entityManager;
    auto& in = E.getInput(c->m_player);
    auto& P = c->m_orbs->m_orbPhysics;
    c->m_weather.changesByItself = false;
    c->m_windSpeed = 3;
    c->m_cloudCover = .2f;
    int kind = 0;
    while (Assets::Instance().getOrbFancyName(kind) != name) kind++;
    c->becomeCharacter(kind);
    g.wait(1);
    const auto start = E.getTransform(c->m_player).pos;

    // The camera goes along with it, from a side given in degrees from where it faces
    float side = 0, away = 3, up = .5f, turned = 0;
    bool follows = true;
    const auto who = [&]() -> glm::vec3 { const auto p = E.getTransform(c->m_played->m_character).pos; return {p.x, p.y, p.z}; };
    photoCamera = [&]
    {
        if (!follows) return;
        const float a = turned + glm::radians(side);
        const glm::vec3 to = who() + glm::vec3(0, .08f, 0);
        glm::vec3 eye = to + glm::vec3(std::sin(a) * away, up, -std::cos(a) * away);
        eye.y = std::max(eye.y, c->heightAt(eye.x, eye.z) + .15f);
        auto& camera = E.getTransform(c->m_camera);
        camera.pos = {eye.x, eye.y, eye.z};
        camera.setOrientation(glm::quatLookAt(glm::normalize(to - eye), glm::vec3(0, 1, 0)));
        E.getCamera(c->m_camera).fovY = glm::radians(32.f);
        E.getCamera(c->m_camera).nearPlane = .1f;
    };
    const auto put = [&](float x, float z, glm::vec2 heading)
    {
        in = CInput();
        auto& body = P.bodies()[E.getOrb(c->m_played->m_character).body];
        body.position = {x, std::max(c->heightAt(x, z), c->m_seaLevel - .3f) + .5, z};
        body.velocity = body.spin = glm::vec3(0);
        c->m_played->m_characterControl.reset(heading);
        turned = std::atan2(heading.x, -heading.y);
        g.wait(.7f);
    };
    const auto snap = [&](const std::string& what, float from, float far = 3, float high = .5f)
    {
        side = from, away = far, up = high;
        g.run(1);
        g.snap("c_" + what);
    };

    // Open, level ground near the start, a hill, and the sea
    glm::vec2 level(0), hill(0), down(0, -1), sea(0);
    float flattest = 1e9f, steepest = 0, depth = 0;
    for (int i = -45; i < 45; i++)
        for (int j = -45; j < 45; j++)
        {
            const float x = start.x + i * 9, z = start.z + j * 9, h = c->heightAt(x, z);
            if (h < c->m_seaLevel - 2 && (depth == 0 || std::hypot(i, j) < depth)) depth = std::hypot(i, j), sea = {x, z};
            if (h < c->m_seaLevel + 1.5f) continue;
            bool prop = false;
            for (int a = -12; a <= 12; a += 3)
                for (int b = -12; b <= 12; b += 3)
                    c->m_collision.forEachPropContact({x + a, c->heightAt(x + a, z + b) + .5f, z + b}, 1.6f, [&](const glm::vec3&, float, float) { prop = true; });
            if (prop) continue;
            float worst = 0;
            for (int a = -10; a <= 10; a += 5) for (int b = -10; b <= 10; b += 5) worst = std::max(worst, std::abs(c->heightAt(x + a, z + b) - h));
            if (worst < flattest) flattest = worst, level = {x, z};
            const auto n = c->normalAt(x, z);
            const glm::vec2 d = glm::vec2(n.x, n.z) / std::max(std::hypot(n.x, n.z), 1e-4f);
            const float fall = (h - c->heightAt(x + d.x * 40, z + d.y * 40)) / 40;
            if (fall > steepest && fall < .5f && c->heightAt(x + d.x * 40, z + d.y * 40) > c->m_seaLevel + 1) steepest = fall, hill = {x, z}, down = d;
        }

    if (only.empty() || only == "moves")
    {
        put(level.x, level.y, {0, -1});
        snap("stands_front", 25);
        snap("stands_back", 200);
        in.forward = true;
        g.wait(1);
        for (int i = 0; i < 3; i++) snap("runs" + std::to_string(i), 70), g.wait(.06f);
        snap("runs_front", 20);
        in.forward = false, in.right = true;
        g.wait(.6f);
        snap("strafes", 15);
        in.right = false, in.backward = true;
        g.wait(.6f);
        snap("backs", 60);
        put(level.x, level.y, {0, -1});
        in.forward = in.jump = true;
        g.wait(.25f);
        snap("leaps", 40);
        g.wait(.45f);
        snap("falls", 40);
        if (c->m_played->m_characterControl.settings.springs)
        {
            put(level.x, level.y, {0, -1});
            in.special = true;
            const auto& control = c->m_played->m_characterControl;
            g.wait(.15f), snap("flips", 40, 3.6f);
            const auto until = [&](bool pressed) { for (sf::Clock k; control.isPressed() != pressed && k.getElapsedTime().asSeconds() < 4;) g.run(1); };
            until(true), g.wait(.06f), snap("pressed", 25, 3.2f);
            until(false), g.wait(.04f), snap("springs", 25, 3.2f, .1f);
            g.wait(.5f), snap("upside_down", 25, 3.2f, .1f);
            // As the game films it
            until(true), until(false);
            follows = false;
            for (int i = 0; i < 4; i++) g.wait(i == 0 ? .1f : .5f), g.snap("c_filmed" + std::to_string(i));
            follows = true;
            until(true), until(false), g.wait(.3f);
            in.special = false;
            for (int i = 0; i < 3; i++) g.wait(.06f), snap("turns_back" + std::to_string(i), 40, 3.6f);
            g.wait(2.5f);
        }
        else if (c->m_played->m_characterControl.settings.glides)
        {
            const auto lift = [&](float high) { put(level.x, level.y, {0, -1}); P.bodies()[E.getOrb(c->m_played->m_character).body].position.y += high; };
            lift(25);
            in.special = true;
            g.wait(.08f), snap("opens0", 200, 3.6f);
            g.wait(.08f), snap("opens1", 200, 3.6f);
            g.wait(.8f), snap("sinks", 25, 3.6f, .2f);
            in.forward = true;
            g.wait(1.5f);
            snap("glides_front", 30, 3.6f, .3f), snap("glides_side", 85, 3.6f, .3f), snap("glides_back", 200, 3.6f, 1), snap("glides_below", 30, 3.2f, -1.4f);
            in.right = true;
            g.wait(.35f), snap("banks", 200, 3.6f, .8f);
            // As the game films it
            lift(25);
            follows = false;
            in.special = in.forward = true;
            for (int i = 0; i < 4; i++) g.wait(1), g.snap("c_filmed" + std::to_string(i));
            follows = true;
            in = CInput();
            g.wait(2);
        }
        else
        {
        put(hill.x, hill.y, down);
        in.special = true;
        g.wait(.15f);
        float fastest = 0;
        for (int i = 0; i < 4; i++) snap("rolls" + std::to_string(i), 60, 3.6f), g.wait(.1f);
        for (int i = 0; i < 25; i++) g.wait(.1f), fastest = std::max(fastest, glm::length(P.bodies()[E.getOrb(c->m_played->m_character).body].velocity));
        printf("rolls down a slope of %.0f degrees at up to %.1f m/s\n", glm::degrees(std::atan(steepest)), fastest);
        in.special = false;
        g.wait(.12f);
        snap("gets_up", 60, 3.6f);
        }
        put(sea.x, sea.y, {0, -1});
        g.wait(1.5f);
        snap("treads_water", 25);
        in.forward = true;
        g.wait(1.5f);
        for (int i = 0; i < 4; i++) snap("swims" + std::to_string(i), 80, 2.6f, .5f), g.wait(.18f);
        put(level.x, level.y, {0, -1});
        c->m_gameTimeOfDay = 23;
        g.wait(.5f);
        snap("night", 25);
        c->m_gameTimeOfDay = 12;
    }
    if (only.empty() || only == "drives")
    {
        for (int i = 0; i < int(c->m_vehicles->all().size()); i++)
        {
            const Vehicle& v = c->m_vehicles->at(i);
            const std::string what = v.build().flies ? "biplane" : v.build().floats ? "watercraft" : v.build().turnsToLook ? "walker" : "buggy";
            const glm::vec2 ahead = v.heading(), out(ahead.y, -ahead.x), at(v.position().x, v.position().z);
            const glm::vec2 from = at + out * (v.build().reach.x + .7f) - ahead * v.build().door;
            put(from.x, from.y, -out);
            if (!c->m_ride->useVehicle()) { printf("could not get into the %s\n", what.c_str()); continue; }
            turned = std::atan2(ahead.x, -ahead.y);
            g.wait(.75f);
            snap(what + "_enters", 60, 5, 1.5f);
            g.wait(2);
            snap(what + "_front", 28, 4.2f, 1.3f);
            snap(what + "_above", 75, 3, 2.2f);
            in.left = true;
            in.forward = !v.build().flies;
            g.wait(.8f);
            turned = std::atan2(v.heading().x, -v.heading().y);
            snap(what + "_steers", 150, 2.6f, 1.7f);
            in = CInput();
            c->m_ride->m_fromCockpit = true;
            follows = false;
            g.wait(1.3f);
            g.snap("c_" + what + "_cockpit");
            follows = true;
            for (int k = 0; k < 4 && c->m_ride->isRiding(); k++) c->m_ride->useVehicle(), g.wait(1.5f);
            if (c->m_ride->isRiding()) printf("still in the %s\n", what.c_str());
        }
    }
    if (only.empty() || only == "speed")
    {
        put(level.x, level.y, {0, -1});
        side = 25, away = 3, up = .5f;
        g.wait(1);
        auto& orb = E.getOrb(c->m_played->m_character);
        const bool is = orb.isFigure;
        const auto time = [&](bool figure)
        {
            orb.isFigure = figure;
            g.run(10);
            glFinish();
            sf::Clock clock;
            g.run(60);
            glFinish();
            return clock.getElapsedTime().asSeconds() / .060f;
        };
        for (const float far : {3.f, 20.f})
        {
            // In turns, and the middle one of many, as other programs disturb it
            away = far;
            std::vector<float> figures, orbs;
            for (int i = 0; i < 15; i++)
            {
                const bool first = i % 2;
                for (const bool figure : {first, !first}) (figure ? figures : orbs).push_back(time(figure && is));
            }
            std::ranges::sort(figures), std::ranges::sort(orbs);
            printf("%.0f m away: %.2f ms a frame (%.2f to %.2f), %.2f as an orb (%.2f to %.2f)\n", far, figures[7], figures[3], figures[11], orbs[7], orbs[3], orbs[11]);
        }
        orb.isFigure = is;
        const auto alone = [&](const char* what, const std::function<void()>& does)
        {
            glFinish();
            sf::Clock clock;
            for (int i = 0; i < 300; i++) does();
            const float cpu = clock.getElapsedTime().asSeconds() / .3f;
            glFinish();
            printf("  %s: %.3f ms, %.3f with the graphics card\n", what, cpu, clock.getElapsedTime().asSeconds() / .3f);
        };
        alone("posing", [&] { c->updateFigures(1e-4f); });
        alone("one shadow", [&] { c->m_figures->drawShadows(1000); });
        alone("eyes", [&] { c->m_figures->drawEyes(); });
    }
    printf("GL errors %d\n", glErrs);
}
