/**
 * @file photos.cpp
 * @brief Takes pictures of the game with a free camera and staged scenes. See tools/README.md.
 *
 * It plays a private copy of Scene_IC_Camp.cpp that play.py patches: photoCamera places the camera
 * and photoHidesHud leaves the instruments out. The scenes are in shots.inc.
 */

#include "Harness.h"
#include "environment/Biplane.h"
#include "environment/Buggy.h"
#include "environment/Walker.h"
#include "environment/Watercraft.h"
#include "environment/Bridge.h"
#include <functional>
#include <cstring>
#include <fstream>
const sf::Vector2u testWindow = std::string(getenv("SIZE") ? getenv("SIZE") : "") == "4K" ? sf::Vector2u{3840, 2160} : getenv("SIZE") ? sf::Vector2u{2560, 1440} : sf::Vector2u{1280, 720};
bool photoHidesHud = true; ///< Leaves out the instruments.
std::function<void()> photoCamera; ///< Places the camera each frame, unless it is empty.
using glm::vec2;
using glm::vec3;

int main(int n, char** a)
{
    TestGame g;
    auto settle = [&](float, float) {
        g.wait(getenv("SIZE") ? 1.6f : .8f);
    };
#include "staging.inc"
    auto take = [&](const char* name, float settle = .6f) {
        g.wait(settle);
        g.snap(name);
        g.run(2);
        printf("took %s\n", name);
        fflush(stdout);
    };
    std::vector<std::pair<std::string, std::function<void()>>> shots;
#include "shots.inc"
    for (auto& [name, f] : shots) {
        bool wanted = n < 2;
        for (int i = 1; i < n; i++) wanted |= name.starts_with(a[i]);
        if (!wanted) continue;
        c->m_latitude = DAYLAT, c->m_longitude = DAYLON;
        f();
    }
    printf("GL errors %d\n", glErrs);
}
