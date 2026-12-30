/**
 * @file animals.cpp
 * @brief Takes pictures of every kind of animal among the plants, and measures what a crowd of them costs.
 *
 * With the name of a kind it only takes pictures of that one.
 */

#include "Harness.h"
#include "environment/Limbs.h"
const sf::Vector2u testWindow{2560, 1440};

/// A bird that hangs where it is put.
struct Still : Bird
{
    Still(const Bird& bird, glm::vec3 place, float yaw = 0) : Bird(bird)
    {
        const glm::quat turn = Limbs::turned(yaw - bird.m_yaw);
        for (auto& j : m_joints) j.position = place + turn * (j.position - bird.m_position), j.rotation = turn * j.rotation;
        m_position = place, m_yaw = yaw;
    }
    void update(const World&, float) override {}
};

int main(int argc, char** argv)
{
    TestGame g;
    auto c = g.camp;
    auto& E = c->m_entityManager;
    if (c->m_played->m_playsCharacter) c->leaveCharacter();
    c->m_weather.changesByItself = false;
    c->m_cloudCover = .3f;
    auto& p = E.getTransform(c->m_player);
    auto& A = *c->m_animals;
    auto& all = A.all();
    const std::string only = argc > 1 ? argv[1] : "";
    const auto put = [&](float x, float z, float yaw, float up)
    {
        const float a = glm::radians(yaw);
        p.pos = {x, c->heightAt(x, z), z};
        p.setOrientation(Heading::facing({std::sin(a), -std::cos(a)}) * glm::angleAxis(up, glm::vec3(1, 0, 0)));
    };
    /// Keeps them from running away from whoever takes the pictures.
    const auto calm = [&](float notices) { for (auto& r : all) r.animal->habits.scares = 0, r.animal->habits.notices = notices; };

    const glm::vec2 s(9450, 9300);
    for (const auto& kind : A.kinds())
    {
        if (!only.empty() && kind.name != only) continue;
        const float size = kind.height();
        const auto stand = [&] { put(s.x, s.y, 60, -.14f); };
        stand();
        g.wait(.5f);
        stand();
        const glm::vec2 ahead = Heading::of(p.orientation()), right(-ahead.y, ahead.x);
        const auto snap = [&](const std::string& what) { stand(), g.run(2), stand(), g.snap("animals_" + kind.name + what); };
        /// Some at a distance that suits their size, turned by an angle, and moved to the right.
        const auto bring = [&](int count, float turn, float aside)
        {
            all.clear();
            A.drop(kind.name, count, s, ahead);
            for (int i = 0; i < count; ++i)
            {
                auto& a = *all[i].animal;
                const glm::vec2 at = s + ahead * (3.2f * size + 1.5f) + right * (aside + 2.2f * size * (i - .5f * (count - 1)));
                const glm::vec2 to = Heading::rotated(-ahead, turn);
                all[i].animal = A.make(kind, at, to, i + 1);
            }
            A.m_big.clear(); // It knows those that are gone
            calm(0);
        };
        bring(2, .5f, 0), calm(30), g.wait(1.5f), snap("_watch");
        bring(2, 1.57f, 0);
        for (auto& r : all) r.animal->m_doing = Animal::Doing::Grazing, r.animal->m_wait = 100;
        g.wait(2.5f), snap("_graze");
        {
            constexpr float turn = 1.57f;
            bring(1, turn, -2.f * size);
            const glm::vec2 way = all[0].animal->heading();
            bring(1, turn, glm::dot(way, right) > 0 ? -2.f * size : 2.f * size);
            all[0].animal->goTo(Heading::flat(all[0].animal->position()) + way * 40.f);
            g.wait(1.f);
            for (int i = 0; i < 3; ++i) g.wait(.25f), snap("_walk" + std::to_string(i));
            if (kind.moves == Animals::Kind::Moves::Flies)
            {
                // Up and away. Each picture is of a still copy in front of the camera, turned by some degrees
                const auto show = [&](const std::string& what, float turned)
                {
                    auto flying = std::move(all[0].animal);
                    all[0].animal = std::make_unique<Still>(static_cast<Bird&>(*flying), flying->position());
                    stand(), g.run(2), stand();
                    const glm::vec2 at = s + ahead * 4.5f;
                    const float up = static_cast<Bird&>(*flying).isAirborne() ? 0.6f : 0.f;
                    all[0].animal = std::make_unique<Still>(static_cast<Bird&>(*flying), glm::vec3(at.x, c->heightAt(at.x, at.y) + up, at.y),
                                                            Limbs::yawOf(ahead) + glm::radians(turned));
                    g.snap("animals_" + kind.name + what);
                    all[0].animal = std::move(flying);
                };
                bring(1, turn, 0);
                auto& b = static_cast<Bird&>(*all[0].animal);
                const auto pass = [&](float seconds) { for (int i = 0; i < seconds * 60; ++i) c->updateAnimals(1 / 60.f); };
                b.takeOff();
                pass(.25f), show("_leap", 120);
                for (int i = 0; i < 4; ++i) pass(.22f), show("_rise" + std::to_string(i), 110);
                b.m_soars = 1000;
                pass(7);
                for (int i = 0; i < 4; ++i) pass(.13f), show("_fly" + std::to_string(i), i * 60.f);
                b.m_soars = 0;
                for (int i = 0; i < 6000 && b.flight() != Bird::Flight::Landing; ++i) c->updateAnimals(1 / 60.f);
                while (b.flight() == Bird::Flight::Landing && b.m_takes - b.m_since > 1.1f) c->updateAnimals(1 / 60.f);
                for (int i = 0; i < 4; ++i) show("_land" + std::to_string(i), 130), pass(.33f);
                continue;
            }
            bring(1, turn, glm::dot(way, right) > 0 ? -9.f * size : 9.f * size);
            // Flees across the picture
            auto& a = *all[0].animal;
            a.habits.scares = a.habits.safe = 1e6f;
            a.m_dodge = std::remainder(Limbs::yawOf(way) - Limbs::yawOf(ahead), 6.2832f) > 0 ? -1.57f : 1.57f;
            for (int i = 0, n = 0; i < 400 && n < 4; ++i)
            {
                a.m_dodgeTime = 9;
                stand(), g.run(1);
                if (std::abs(glm::dot(Heading::flat(a.position()) - s, right)) < (2.f - n) * 1.3f * size) stand(), g.snap("animals_" + kind.name + "_run" + std::to_string(n++));
            }
        }
    }

    if (only.empty() || only == "crowd")
    {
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
        glm::vec2 with(0), without(0);
        constexpr int TURNS = 5;
        for (int i = 0; i < TURNS; ++i)
        {
            all.clear();
            without += time() / float(TURNS);
            for (int k = 0; k < int(A.kinds().size()); ++k) A.drop(A.kinds()[k].name, 60, {9900 + k * 12, 9300}, {1, 0});
            calm(0);
            with += time() / float(TURNS);
        }
        printf("60 of every kind: gpu %.2f ms, without %.2f; whole frame %.2f ms, without %.2f\n", with.x, without.x, with.y, without.y);
        sf::Clock k;
        for (int i = 0; i < 100; ++i) c->updateAnimals(1 / 60.f);
        printf("moving them %.2f ms\n", k.getElapsedTime().asSeconds() * 10);
        view(), g.snap("animals_crowd");
    }
    printf("GL errors %d\n", glErrs);
}
