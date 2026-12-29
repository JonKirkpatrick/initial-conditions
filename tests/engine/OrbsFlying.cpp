/**
 * @file OrbsFlying.cpp
 * @brief Birds and wasps in the real world.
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
        auto& in = E.getInput(c->m_player);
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

        auto isF = [&](SoAEntityHandle h)
        {
            return E.getTag(h) == "orbFancy" &&
                   c->m_orbs->m_orbFancyMovements[E.getOrb(h).speciesIdx].flight != OrbFlight::None;
        };
        auto cnt = [&](const char* n)
        {
            int f = 0, l = 0, r = 0, bad = 0, sea = 0, under = 0;
            for (auto& b : P.bodies())
            {
                if (!isF(b.owner)) continue;
                auto m = E.getOrb(b.owner).trip.mood;
                f += m == OrbMood::Flying;
                l += m == OrbMood::Landing;
                r += m == OrbMood::Resting;
                float g = c->heightAt(b.position.x, b.position.z);
                bad += !std::isfinite(b.position.y);
                under += b.position.y < g;
                sea += m == OrbMood::Resting && g < c->m_seaLevel;
            }
            printf("  flyers %s: flying %d landing %d resting %d, in sea %d under ground %d bad %d; awake %d\n", n, f,
                   l, r, sea, under, bad, P.awakeCount());
            return bad + under + sea;
        };
        int bad = cnt("start");
        std::vector<double> v;
        for (int s = 1; s <= 150; s++)
        {
            for (int k = 0; k < 60; k++)
            {
                sf::Clock q;
                c->updateOrbPhysics(1 / 60.f);
                v.push_back(q.getElapsedTime().asMicroseconds() / 1e3);
            }
            if (s % 30 == 0) bad += cnt((std::to_string(s) + " s").c_str());
        }
        std::sort(v.begin(), v.end());
        printf("  per frame: median %.2f ms, 99%% %.2f, worst %.2f\n", v[v.size() / 2], v[v.size() * 99 / 100],
               v.back());
        ck("flyers stay above ground and rest on land", !bad);
        // walk into a resting flyer
        {
            int ok = 0, n = 0;
            for (int f : {3, 4})
            {
                SoAEntityHandle h{};
                for (auto& b : P.bodies())
                    if (isF(b.owner) && E.getOrb(b.owner).speciesIdx == f && b.asleep && E.getOrb(b.owner).radius > .6)
                    {
                        h = b.owner;
                        break;
                    }
                if (!h.valid()) continue;
                n++;
                auto p = E.getTransform(h).pos;
                t.pos = {p.x, 0, p.z + 5};
                t.pos.y = c->heightAt(t.pos.x, t.pos.z);
                t.setRotation(0, 0, 0);
                t.velocity = {};
                for (int i = 0; i < 240; i++)
                {
                    in.forward = true;
                    c->sMovement(1 / 60.f);
                }
                in.forward = false;
                auto m = E.getOrb(h).trip.mood;
                printf("  pushed flyer %d: mood %d\n", f, (int)m);
                ok += m == OrbMood::Flying || m == OrbMood::Landing;
            }
            ck("takes off when shoved", ok == n && n == 2);
        }
        // pictures: follow a bird and a wasp
        t.velocity = {};
        for (int f : {3, 4})
        {
            SoAEntityHandle h{};
            for (int tries = 0; tries < 1200; tries++)
            {
                c->updateOrbPhysics(1 / 60.f);
                for (auto& b : P.bodies())
                    if (isF(b.owner) && E.getOrb(b.owner).speciesIdx == f &&
                        E.getOrb(b.owner).trip.mood == OrbMood::Flying && E.getOrb(b.owner).radius > .7)
                    {
                        double tl = std::abs((b.orientation * glm::vec3(1, 0, 0)).y);
                        double alt = b.position.y - c->heightAt(b.position.x, b.position.z);
                        if (alt > 5 * (f == 3) + 2 && (f == 4 || tl > .45))
                        {
                            h = b.owner;
                        }
                    }
                if (h.valid()) break;
            }
            if (!h.valid())
            {
                puts("  no pose");
                continue;
            }
            auto p = E.getTransform(h).pos;
            auto o = E.getTransform(h).orientation();
            auto fw = o * glm::vec3(0, 0, -1);
            t.pos = {p.x - fw.x * 9, 0, p.z - fw.z * 9};
            t.pos.y = c->heightAt(t.pos.x, t.pos.z);
            float yaw = glm::degrees(std::atan2(-(p.x - t.pos.x), -(p.z - t.pos.z)));
            float pitch = glm::degrees(std::atan2(p.y - t.pos.y - 1.72f, 9.f));
            t.setRotation(pitch, yaw, 0);
            g.snap(f == 3 ? "bird" : "wasp");
        }
        c.reset();
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
