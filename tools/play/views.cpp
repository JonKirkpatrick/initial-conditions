/**
 * @file views.cpp
 * @brief Takes pictures at a few places of the real level, and measures how long a frame takes there.
 *
 * ROCKS=1 looks for clusters of boulders instead. BARE=1 leaves out all plants that grow by themselves.
 */

#include "Harness.h"
const sf::Vector2u testWindow{1920, 1080};

int main()
{
    sf::Clock start;
    TestGame g;
    auto c = g.camp;
    auto& E = c->m_entityManager;
    if (c->m_played->m_playsCharacter) c->leaveCharacter();
    printf("started in %.1f s\n", start.getElapsedTime().asSeconds());
    auto& p = E.getTransform(c->m_player);
    c->m_weather.changesByItself = false;
    c->m_windDirection = {-.9f, .436f};
    c->m_windSpeed = 4;
    c->m_cloudCover = .3f;
    if (getenv("BARE")) c->m_plantSeed.reset(), c->m_wildPlants->keepClear({}, c->m_collision), c->m_wildPlants.reset();
    else {
        auto keep = c->m_wildPlants->m_keepClear;
        c->m_wildPlants->keepClear(keep, c->m_collision);
        sf::Clock k;
        c->updateWildPlants();
        printf("w_ planting everything takes %.0f ms\n", k.getElapsedTime().asSeconds() * 1000);
    }
    printf("w_ %zu vehicles parked, %zu waiting\n", c->m_vehicles->m_vehicles.size(), c->m_vehicles->m_waitingVehicles.size());
    auto look = [&](float x, float z, float yaw, float up, float high, const char* n) {
        p.pos = {x, std::max(c->heightAt(x, z), c->m_seaLevel) + high, z};
        p.pos.y = std::max(p.pos.y, 6.f);
        const float a = glm::radians(yaw);
        const glm::quat q = Heading::facing({std::sin(a), -std::cos(a)}) * glm::angleAxis(up, glm::vec3(1, 0, 0));
        g.wait(1.5f);
        p.pos.y = std::max(c->heightAt(x, z), c->m_seaLevel) + high;
        p.setOrientation(q);
        g.run(3);
        p.setOrientation(q);
        g.snap(n);
        if (!c->m_wildPlants) {
            g.run(20);
            glFinish();
            sf::Clock k;
            g.run(200);
            glFinish();
            printf("BARE %s %.2f ms\n", n, k.getElapsedTime().asSeconds() * 5);
            fflush(stdout);
            return;
        }
        auto& w = *c->m_wildPlants;
        const auto camera = E.getTransform(c->m_camera).pos;
        const glm::mat4 v = glm::make_mat4(Camera::getViewMatrix(E.getTransform(c->m_camera)).data()), pr = glm::make_mat4(Camera::getProjectionMatrix(E.getCamera(c->m_camera)).data());
        glm::mat4 vp = pr * glm::mat4(glm::mat3(v));
        sf::Clock cpu;
        w.draw({vp, {camera.x, camera.y, camera.z}});
        const float t = cpu.getElapsedTime().asSeconds() * 1000;
        const auto d = w.drawn();
        const auto time = [&] {
            g.run(20);
            glFinish();
            sf::Clock k;
            g.run(200);
            glFinish();
            return k.getElapsedTime().asSeconds() * 5;
        };
        const float with = time();
        auto keep = std::move(c->m_wildPlants);
        const auto seed = c->m_plantSeed;
        c->m_plantSeed.reset();
        const float without = time();
        c->m_plantSeed = seed;
        c->m_wildPlants = std::move(keep);
        size_t n1 = 0;
        for (auto& [k, cell] : w.m_trees) n1 += cell.plants.size();
        size_t n2 = 0;
        for (auto& [k, cell] : w.m_plants) n2 += cell.plants.size();
        printf("%-8s %.2f ms, without %.2f; in view %zu trees %zu plants %.2f M triangles, view pass %.2f ms cpu; around %zu trees %zu plants, solid %zu\n", n, with, without, d.trees, d.plants, d.triangles / 1e6, t, n1, n2, c->m_collision.m_props.size() - c->m_collision.m_freeProps.size());
        fflush(stdout);
    };
    if (getenv("ROCKS")) {
        std::vector<std::pair<int, glm::vec4>> best;
        auto& w = *c->m_wildPlants;
        for (int i = 0; i < 4; i++) {
            glm::vec4 b(0);
            int most = -1;
            for (auto& [k, cell] : w.m_rocks) for (auto& r : cell.plants) {
                auto a = r.instance.positionAndScale;
                if (glm::distance(glm::vec2(a.x, a.z), {11000, 8900}) > 1500) continue;
                bool far = true;
                for (auto& o : best) far &= glm::distance(glm::vec2(o.second.x, o.second.z), glm::vec2(a.x, a.z)) > 300;
                if (!far) continue;
                int n = 0;
                for (auto& [k2, c2] : w.m_rocks) for (auto& q : c2.plants) if (glm::distance(glm::vec2(q.instance.positionAndScale.x, q.instance.positionAndScale.z), glm::vec2(a.x, a.z)) < 28) n++;
                if (n > most) most = n, b = a;
            }
            best.push_back({most, b});
        }
        int i = 0;
        for (auto& [n, a] : best) {
            const float yaw = 90.f * i + 20, r = glm::radians(yaw);
            look(a.x - std::sin(r) * 15, a.z + std::cos(r) * 15, yaw, -.05f, 2.4f, ("r_" + std::to_string(i++)).c_str());
        }
        return 0;
    }
    look(11874, 8309, 230, .03f, 2, "w_start");
    look(11760, 8390, 250, .0f, 2, "w_shore");
    if (!getenv("BARE")) look(10422, 9701, 0, .08f, 2, "w_fence");
    look(9900, 9300, 90, -.25f, 120, "w_air");
    look(9450, 9300, 60, .10f, 2, "w_woods");
    look(9000, 8000, 200, .08f, 3, "w_hill");
    look(9560, 9420, 300, .12f, 2, "w_under");
    printf("GL errors %d\n", glErrs);
}
