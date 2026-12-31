/**
 * @file firelight.cpp
 * @brief The campfire near the start and the fireflies around it, by day, at dusk and at night, and how long a frame takes there.
 *
 * ARGS=look only takes pictures, and ARGS=speed only measures.
 */

#include "Harness.h"
#include <functional>
const sf::Vector2u testWindow{2560, 1440};
bool photoHidesHud = true;
std::function<void()> photoCamera;

int main(int n, char** a)
{
    const std::string only = n > 1 ? a[1] : "";
    TestGame g;
    auto c = g.camp;
    auto& E = c->m_entityManager;
    if (c->m_played->m_playsCharacter) c->leaveCharacter();
    c->m_weather.changesByItself = false;
    c->m_windDirection = {-.9f, .436f};
    c->m_windSpeed = 2;
    c->m_cloudCover = .3f;
    auto& me = E.getTransform(c->m_player);
    g.wait(4);
    if (c->m_firesAndFireflies->fires().empty()) return printf("FAIL  there is no campfire\n"), 1;
    const glm::vec3 fire = c->m_firesAndFireflies->fires()[0].ground();
    auto when = [&](double hour) {
        c->m_gameTimeOfDay = hour;
        c->updateAstronomySystem();
        c->updateShadowSun();
    };
    auto stand = [&](glm::vec2 from, glm::vec2 ahead) {
        me.pos = {from.x, c->heightAt(from.x, from.y), from.y};
        me.velocity = {};
        me.setOrientation(Heading::facing(ahead) * glm::angleAxis(-.08f, glm::vec3(1, 0, 0)));
    };

    if (only != "look") {
        photoHidesHud = false;
        for (auto [name, hour] : {std::pair("day", 15.0), {"dusk", 20.6}, {"night", 23.5}}) {
            when(hour);
            for (int way = 0; way < 4; ++way) {
                const float turn = glm::radians(90.f * way);
                const glm::vec2 ahead(std::sin(turn), -std::cos(turn));
                stand(glm::vec2(fire.x, fire.z) - ahead * 9.f, ahead);
                g.wait(.5f);
                auto time = [&] {
                    g.run(20);
                    glFinish();
                    sf::Clock k;
                    g.run(200);
                    glFinish();
                    return k.getElapsedTime().asSeconds() * 5;
                };
                const float with = time();
                auto kept = std::move(c->m_firesAndFireflies->m_fires);
                auto most = std::move(c->m_firesAndFireflies->m_fireflies.m_flies);
                auto model = std::move(Assets::Instance().m_modelMap["Campfire"]); // Or it would find them again
                const float without = time();
                Assets::Instance().m_modelMap["Campfire"] = std::move(model);
                c->m_firesAndFireflies->m_fires = std::move(kept);
                c->m_firesAndFireflies->m_fireflies.m_flies = std::move(most);
                g.run(2);
                printf("%s%d %.2f ms, without %.2f; %d fireflies shine of %d\n", name, way, with, without,
                       c->m_firesAndFireflies->fireflies().shining(), c->m_firesAndFireflies->fireflies().living());
                fflush(stdout);
            }
        }
    }

    if (only != "speed") {
        photoHidesHud = true;
        // Without a headlamp
        c->m_headlightState = Scene_IC_Camp::HeadlightState::Off;
        auto shoot = [&](std::string name, glm::vec3 from, glm::vec3 to, float fov = 45) {
            photoCamera = [=, &E] {
                const glm::vec3 eye = from;
                auto& t = E.getTransform(c->m_camera);
                t.pos = {eye.x, std::max(eye.y, c->heightAt(eye.x, eye.z) + .4f), eye.z};
                t.setOrientation(glm::quatLookAt(glm::normalize(to - glm::vec3(t.pos.x, t.pos.y, t.pos.z)), glm::vec3(0, 1, 0)));
                E.getCamera(c->m_camera).fovY = glm::radians(fov);
                E.getCamera(c->m_camera).nearPlane = .15f;
            };
            g.wait(.25f);
            g.snap(name);
        };
        stand({fire.x - 6, fire.z + 6}, {0, -1});
        for (auto [name, hour] : {std::pair("day", 15.0), {"sunset", 19.6}, {"dusk", 20.05}, {"night", 23.5}}) {
            when(hour);
            g.wait(1);
            const std::string s = name;
            printf("%s: sun %.2f, daylight %.2f, %d fireflies shine\n", name, c->m_astroState.sunDirection.y, c->daylight(), c->m_firesAndFireflies->fireflies().shining());
            shoot("f_near_" + s, fire + glm::vec3(.6f, 1.5f, 3.6f), fire + glm::vec3(0, .55f, 0));
            shoot("f_camp_" + s, fire + glm::vec3(5, 4, 17), fire + glm::vec3(0, .6f, 0));
            shoot("f_reeds_" + s, fire + glm::vec3(-14, 2.4f, 16), fire + glm::vec3(-22, .5f, 32));
            if (s == "night") shoot("f_above", fire + glm::vec3(1, 7, 2), fire), shoot("f_far", fire + glm::vec3(-25, 12, 70), fire);
        }
        for (int kind = 0; kind < 3; ++kind) {
            c->becomeCharacter(kind);
            g.run(2);
            const glm::vec2 at(fire.x - .6f + .6f * kind, fire.z - 1.6f), ahead(.5f, .87f);
            auto& body = c->m_characters->m_physics.bodies()[E.getBall(c->m_played->m_character).body];
            body.position = body.previous = glm::dvec3(at.x, c->heightAt(at.x, at.y) + body.radius + .02, at.y);
            body.velocity = {};
            c->m_played->m_characterControl.reset(glm::normalize(ahead));
            g.wait(.6f);
            shoot("f_with" + std::to_string(kind), fire + glm::vec3(2.6f, 1.6f, 3.2f), fire + glm::vec3(-.2f, .5f, -.8f));
            if (kind == 1) shoot("f_shadow", fire + glm::vec3(-3.f, 3.5f, -7.f), fire + glm::vec3(0, .3f, -1.f));
        }
        // As one plays it
        photoCamera = nullptr;
        c->m_headlightState = Scene_IC_Camp::HeadlightState::Auto;
        g.wait(2);
        g.snap("f_play");
    }
    printf("GL errors %d\n", glErrs);
}
