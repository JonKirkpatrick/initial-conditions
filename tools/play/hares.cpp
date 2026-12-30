/**
 * @file hares.cpp
 * @brief Takes pictures of hares among the plants, and measures what a crowd of them costs.
 */

#include "Harness.h"
const sf::Vector2u testWindow{2560, 1440};

int main()
{
    TestGame g;
    auto c = g.camp;
    auto& E = c->m_entityManager;
    if (c->m_played->m_playsCharacter) c->leaveCharacter();
    c->m_weather.changesByItself = false;
    c->m_cloudCover = .3f;
    auto& p = E.getTransform(c->m_player);
    auto& H = c->m_hares->all();
    H.clear();
    const auto put = [&](float x, float z, float yaw, float up)
    {
        const float a = glm::radians(yaw);
        p.pos = {x, c->heightAt(x, z), z};
        p.setOrientation(Heading::facing({std::sin(a), -std::cos(a)}) * glm::angleAxis(up, glm::vec3(1, 0, 0)));
    };
    /// Settings that keep them from running away from whoever takes the pictures.
    const auto calm = [&](float notices) { for (auto& r : H) r.hare.settings.scares = 0, r.hare.settings.notices = notices; };
    const glm::vec2 spots[] = {{9450, 9300}, {10422, 9701}};
    int n = 0;
    for (glm::vec2 s : spots)
    {
        const auto stand = [&](float yaw = 60) { put(s.x, s.y, yaw, -.2f); };
        stand();
        g.wait(1.5f);
        stand();
        const glm::vec2 ahead = Heading::of(p.orientation()), right(-ahead.y, ahead.x);
        const std::string name = "hares_" + std::to_string(n++);
        const auto snap = [&](const char* what) { stand(), g.run(2), stand(), g.snap(name + what); };
        H.clear();
        c->m_hares->drop(3, s - ahead * 3.f, ahead);
        calm(20);
        g.wait(1.2f), snap("_near");
        // From one side to the other
        H.clear();
        c->m_hares->drop(2, s - ahead * 3.f - right * 2.5f, ahead);
        calm(0);
        for (auto& r : H) r.hare.m_yaw = std::atan2(-right.x, -right.y), r.hare.goTo(Heading::flat(r.hare.position()) + right * 9.f);
        g.wait(.5f);
        for (int i = 0; i < 4; ++i) g.wait(.17f), snap(("_hop" + std::to_string(i)).c_str());
        H.clear();
        c->m_hares->drop(2, s - ahead * 3.f, ahead);
        calm(0);
        for (auto& r : H) r.hare.m_yaw += 1.2f, r.hare.m_doing = Hare::Doing::Grazing, r.hare.m_wait = 100;
        g.wait(2.f), snap("_graze");
    }

    // A crowd, all of it in view. With and without them in turn, as the clouds and the orbs change all the time
    const auto view = [&] { put(9900, 9300, 90, -.1f); };
    view();
    g.wait(2);
    GLuint q;
    glGenQueries(1, &q);
    const auto time = [&]
    {
        std::vector<float> gpu, cpu;
        g.run(10);
        for (int i = 0; i < 60; ++i)
        {
            view();
            glFinish();
            sf::Clock k;
            glBeginQuery(GL_TIME_ELAPSED, q);
            g.run(1);
            glEndQuery(GL_TIME_ELAPSED);
            glFinish();
            cpu.push_back(k.getElapsedTime().asMicroseconds() / 1000.f);
            GLuint64 ns = 0;
            glGetQueryObjectui64v(q, GL_QUERY_RESULT, &ns);
            gpu.push_back(ns / 1e6f);
        }
        std::ranges::sort(gpu), std::ranges::sort(cpu);
        return glm::vec2(gpu[30], cpu[30]);
    };
    H.clear();
    c->m_hares->drop(300, {9900, 9300}, {1, 0});
    calm(0);
    std::vector<Hares::Resident> crowd = H;
    glm::vec2 with(0), without(0);
    constexpr int TURNS = 6;
    for (int i = 0; i < TURNS; ++i)
    {
        H.clear();
        without += time() / float(TURNS);
        H = crowd;
        with += time() / float(TURNS);
    }
    printf("300 hares: gpu %.2f ms, without %.2f; whole frame %.2f ms, without %.2f\n", with.x, without.x, with.y, without.y);
    // Where the time goes
    for (int part = 0; part < 4; ++part)
    {
        std::vector<float> ms;
        for (int i = 0; i < 60; ++i)
        {
            view(), g.run(1), glFinish();
            sf::Clock k;
            if (part == 0) c->updateHares(1 / 60.f);
            if (part == 1) c->updateHares(1 / 60.f), glFinish();
            if (part == 2) c->m_orbPass->update(E, p, c->m_shadowSunDirection);
            if (part == 3) c->sRender();
            ms.push_back(k.getElapsedTime().asMicroseconds() / 1000.f);
        }
        std::ranges::sort(ms);
        printf("  %s %.2f ms\n", std::array{"updateHares", "updateHares and finish", "orbs", "sRender"}[part], ms[30]);
    }
    sf::Clock k;
    for (int i = 0; i < 100; ++i) c->updateHares(1 / 60.f);
    printf("moving them %.2f ms\n", k.getElapsedTime().asSeconds() * 10);
    view(), g.snap("hares_crowd");
    printf("GL errors %d\n", glErrs);
}
