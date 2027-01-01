/**
 * @file landmarks.cpp
 * @brief Pictures of landmarks that tools/landmarks made, where they really stand, and what they cost.
 *
 * It plays the private copy of Scene_IC_Camp.cpp that play.py patches, see photos.cpp. play.py puts them in the level.
 */

#include "Harness.h"
#include "environment/Bridge.h"
#include <cstring>
#include <fstream>
#include <functional>
const sf::Vector2u testWindow{1920, 1080};
bool photoHidesHud = true;
std::function<void()> photoCamera;
using glm::vec2;
using glm::vec3;

int main(int n, char** a)
{
    TestGame g;
    const auto settle = [&](float, float) { g.wait(1.6f); };
#include "staging.inc"
    air(4, .3f);
    for (int i = 1; i < n; i++) { // name x z yaw-of-the-front size, with commas
        char name[64];
        float x, z, yaw, size;
        if (std::sscanf(a[i], "%63[^,],%f,%f,%f,%f", name, &x, &z, &yaw, &size) != 5) continue;
        const vec2 front{std::cos(glm::radians(yaw)), -std::sin(glm::radians(yaw))};
        go(x + front.x * size * 1.6f, z + front.y * size * 1.6f);
        const float ground = H(x, z);
        double best = 12; // The hour when the sun shines on its front
        for (double hour = 7, most = -1; hour <= 19; hour += .5) {
            when(2026, 8, 4, hour);
            const auto to = c->m_astroState.sunDirection;
            const vec3 sun = glm::normalize(vec3(to.x, to.y, to.z));
            const double lit = sun.y > .25f ? glm::dot(vec2(sun.x, sun.z), turn(front, 25)) : -1;
            if (lit > most) most = lit, best = hour;
        }
        when(2026, 8, 4, best);
        const auto from = [&](const char* kind, float angle, float far, float up, float fov) {
            const vec2 way = turn(front, angle), p = vec2(x, z) + way * far * size;
            still({p.x, std::max(H(p.x, p.y) + 1.7f, ground + up * size), p.y}, {x, ground + .28f * size, z}, fov);
            g.wait(1.2f);
            g.snap(std::string("landmark_") + name + "_" + kind);
            g.run(20);
            glFinish();
            sf::Clock clock;
            g.run(150);
            glFinish();
            printf("%s %s: %.2f ms\n", name, kind, clock.getElapsedTime().asSeconds() * 1000 / 150);
            fflush(stdout);
        };
        from("front", 0, 1.7f, 0, 42);
        from("corner", 35, 1.6f, .25f, 42);
        from("air", -40, 1.7f, 1.1f, 42);
    }
}
