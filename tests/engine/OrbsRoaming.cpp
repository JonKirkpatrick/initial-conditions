/**
 * @file OrbsRoaming.cpp
 * @brief Orbs left to themselves for two minutes, and how they come when called.
 */

#include "Harness.h"

const sf::Vector2u testWindow{960, 540};

int main()
{
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& t = E.getTransform(c->m_player);
        auto wait = [&](float s)
        {
            g.wait(s);
        };

        auto& P = c->m_orbs->m_orbPhysics;
        wait(1);

        wait(1);
        t.pos.y = c->heightAt(t.pos.x, t.pos.z);
        t.setRotation(0, 0, 0);
        ck("settings per species", c->m_orbs->m_orbMovements.size() == 7 && c->m_orbs->m_orbFancyMovements.size() == 5 &&
                                       c->m_orbs->m_orbMovements[4].strength == 6.5f && c->m_orbs->m_orbFancyMovements[1].angle == 60);
        auto count = [&](const char* n)
        {
            int r = 0, bo = 0, ro = 0, sea = 0, bad = 0, fallen = 0;
            for (auto& b : P.bodies())
            {
                if (c->m_orbs->m_orbFancyMovements[E.getOrb(b.owner).speciesIdx % 5].flight != OrbFlight::None &&
                    E.getTag(b.owner) == "orbFancy")
                    continue;
                auto& o = E.getOrb(b.owner);
                auto m = o.trip.mood;
                r += m == OrbMood::Resting;
                bo += m == OrbMood::Bouncing;
                ro += m == OrbMood::Rolling;
                sea += c->heightAt(b.position.x, b.position.z) < c->m_seaLevel;
                bad += !std::isfinite(b.position.y);
                fallen += (b.orientation * glm::vec3(0, 1, 0)).y < .7;
            }
            printf("  %s: resting %d bouncing %d rolling %d fallen %d on seabed %d bad %d awake %d\n", n, r, bo, ro,
                   fallen, sea, bad, P.awakeCount());
        };
        count("start");
        std::vector<double> v;
        for (int s = 1; s <= 120; s++)
        {
            for (int k = 0; k < 60; k++)
            {
                sf::Clock q;
                c->updateOrbPhysics(1 / 60.f);
                v.push_back(q.getElapsedTime().asMicroseconds() / 1e3);
            }
            if (s == 10 || s == 30 || s == 60 || s == 90 || s == 120) count((std::to_string(s) + " s").c_str());
        }
        std::sort(v.begin(), v.end());
        printf("  orbs per frame: median %.2f ms, 99%% %.2f, worst %.2f\n", v[v.size() / 2], v[v.size() * 99 / 100],
               v.back());
        {
            std::vector<SoAEntityHandle> who;
            for (auto& b : P.bodies())
                if (!(E.getTag(b.owner) == "orbFancy" &&
                      c->m_orbs->m_orbFancyMovements[E.getOrb(b.owner).speciesIdx].flight != OrbFlight::None) &&
                    std::hypot(b.position.x - t.pos.x, b.position.z - t.pos.z) < 100)
                    who.push_back(b.owner);
            auto near = [&]
            {
                std::vector<double> d;
                for (auto h : who)
                {
                    auto q = E.getTransform(h).pos;
                    d.push_back(std::hypot(q.x - t.pos.x, q.z - t.pos.z));
                }
                std::sort(d.begin(), d.end());
                return std::pair(d[d.size() / 2], d[d.size() * 9 / 10]);
            };
            auto n0 = near();
            c->m_orbs->callOrbs(100);
            wait(4);
            g.snap("OrbsRoaming_call1");
            for (int i = 0; i < 60 * 35; i++) c->updateOrbPhysics(1 / 60.f);
            auto n1 = near();
            g.snap("OrbsRoaming_call2");
            printf("  called %zu: median distance %.0f -> %.0f m, 90%% %.0f -> %.0f m\n", who.size(), n0.first,
                   n1.first, n0.second, n1.second);
            ck("called orbs come", who.size() >= 20 && n1.first < n0.first * .5);
        }
        c.reset();
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
