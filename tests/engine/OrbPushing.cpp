/**
 * @file OrbPushing.cpp
 * @brief Walking into orbs of every kind and size.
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
        for (auto& b : P.bodies())
        {
            auto& o = E.getOrb(b.owner);
            o.trip.mood = OrbMood::Resting;
            o.trip.restTime = 1e6;
        }
        // open flat ground: find a level spot
        float X0 = 0, Z0 = 0;
        {
            double best = 1e9;
            for (int i = -20; i < 20; i++)
                for (int j = -20; j < 20; j++)
                {
                    float x = t.pos.x + i * 15, z = t.pos.z + j * 15;
                    double w = 0;
                    for (int a = -2; a <= 2; a++)
                        for (int b = -2; b <= 2; b++) w = std::max(w, 1.0 - c->normalAt(x + a * 6, z + b * 6).y);
                    if (w < best && c->heightAt(x, z) > c->m_seaLevel + 3)
                    {
                        best = w;
                        X0 = x;
                        Z0 = z;
                    }
                }
            printf("  level spot, steepest nearby %.1f deg\n", glm::degrees(std::acos(1 - best)));
        }
        auto clear = [&]
        {
            for (auto& b : P.bodies())
            {
                if (std::hypot(b.position.x - X0, b.position.z - Z0) < 25)
                {
                    b.position.x += 60;
                    b.position.y = c->heightAt(b.position.x, b.position.z) + b.radius + 1;
                    b.asleep = false;
                }
            }
        };
        auto put = [&](SoAEntityHandle h, float x, float z, float yaw)
        {
            auto& o = E.getOrb(h);
            if (o.body < 0) c->m_orbs->startOrbPhysics(h, E.getTag(h) == "orbFancy");
            auto& b = P.bodies()[o.body];
            o.trip = OrbTrip{};
            o.trip.restTime = 1e6;
            o.getUpDelay = -1;
            P.releaseAttitude(o.body);
            b.orientation = glm::angleAxis(yaw, glm::vec3(0, 1, 0));
            b.velocity = b.spin = {};
            b.position = {x, c->heightAt(x, z) + b.groundRadius, z};
            b.previous = b.position;
            b.previousOrientation = b.orientation;
            b.asleep = true;
            E.getTransform(h).pos = {x, (float)b.position.y, z};
        };
        const float dt = 1 / 60.f;
        auto still = [&]
        {
            t.velocity = {};
            c->m_entityManager.getPhysics(c->m_player).onGround = true;
        };
        auto walk = [&](SoAEntityHandle h, float secs, bool sprint)
        {
            float x0 = t.pos.x, z0 = t.pos.z;
            auto p0 = E.getTransform(h).pos;
            std::vector<double> st;
            double gap = 1e9;
            glm::vec2 l(t.pos.x, t.pos.z);
            for (int i = 0; i < secs * 60; i++)
            {
                in.forward = true;
                in.sprint = sprint;
                c->sMovement(dt);
                glm::vec2 n(t.pos.x, t.pos.z);
                st.push_back(glm::distance(n, l) / dt);
                l = n;
                auto q = E.getTransform(h).pos;
                double g = std::hypot(q.x - n.x, q.z - n.y);
                gap = std::min(gap, g);
            }
            in.forward = in.sprint = false;
            double jit = 0;
            for (size_t i = st.size() / 2 + 1; i < st.size(); i++) jit = std::max(jit, std::abs(st[i] - st[i - 1]));
            auto q = E.getTransform(h).pos;
            double v = 0;
            for (size_t i = st.size() / 2; i < st.size(); i++) v += st[i];
            v /= st.size() - st.size() / 2;
            struct R
            {
                double me, orb, gap, v, jit;
            };
            return R{std::hypot(t.pos.x - x0, t.pos.z - z0), std::hypot(q.x - p0.x, q.z - p0.z), gap, v, jit};
        };
        auto start = [&](float x, float z)
        {
            t.pos = {x, c->heightAt(x, z), z};
            t.setRotation(0, 0, 0);
            still();
        };
        auto& orbs = E.getEntities("orb");
        bool all = true, through = false;
        for (float r : {.2f, .5f, 1.f, 1.5f})
        {
            SoAEntityHandle h = orbs[0];
            double bd = 1e9;
            for (auto e : orbs)
            {
                if (E.getOrb(e).body < 0) continue;
                double d = std::abs(E.getOrb(e).radius - r);
                if (d < bd)
                {
                    bd = d;
                    h = e;
                }
            }
            for (bool sp : {false, true})
            {
                clear();
                put(h, X0, Z0, 0);
                start(X0, Z0 + r * 1.15f + 1.2f);
                auto q = walk(h, 4, sp);
                printf("  creature r %.2f %s: I moved %.1f m, it moved %.1f m, my speed %.1f m/s, biggest change per "
                       "frame %.2f, closest centre %.2f (touching %.2f)\n",
                       E.getOrb(h).radius, sp ? "sprint" : "walk  ", q.me, q.orb, q.v, q.jit, q.gap, r * 1.144 + .65);
                all &= q.orb > 1.5;
                through |= q.gap < r * 1.144 + .45;
            }
        }
        ck("every size can be pushed", all);
        ck("never walks into one", !through);
        {
            const char* N[] = {"Yaro", "Tomosuke", "Ojo"};
            bool ok = true;
            for (int f = 0; f < 3; f++)
                for (float yaw : {0.f, 1.57f, 3.14f, .8f})
                {
                    auto h = E.getEntities("orbFancy")[f];
                    clear();
                    put(h, X0, Z0, yaw);
                    start(X0, Z0 + 3.f);
                    auto q = walk(h, 4, false);
                    if (q.orb < 1.5) printf("  %s yaw %.1f: stuck, it moved %.2f\n", N[f], yaw, q.orb);
                    ok &= q.orb > 1.5;
                }
            ck("fancies can be pushed from every side", ok);
        }
        {
            clear();
            std::vector<SoAEntityHandle> ring;
            for (auto e : orbs)
            {
                if (E.getOrb(e).body >= 0 && E.getOrb(e).radius > .9 && ring.size() < 7) ring.push_back(e);
            }
            for (int i = 0; i < 7; i++)
            {
                float a = i * 6.2832f / 7;
                put(ring[i], X0 + std::cos(a) * 2.45f, Z0 + std::sin(a) * 2.45f, a);
            }
            start(X0, Z0);
            auto q = walk(ring[0], 6, false);
            printf("  ringed by 7 large ones: got %.1f m in 6 s\n", q.me);
            ck("can push out of a ring", q.me > 6);
        }
        {
            clear();
            auto& w = c->m_placedProps->m_propGroups[0].placed[4].positionAndScale;
            auto h = orbs[0];
            for (auto e : orbs)
                if (E.getOrb(e).body >= 0 && std::abs(E.getOrb(e).radius - 1) < .05) h = e;
            float r = E.getOrb(h).radius;
            put(h, w.x, w.z + .7f * w.w + r + .3f, 0);
            start(w.x, w.z + .7f * w.w + 2 * r + 2.5f);
            double x = w.x, z = w.z;
            double worst = 1e9;
            for (int i = 0; i < 300; i++)
            {
                in.forward = true;
                c->sMovement(dt);
                auto q = E.getTransform(h).pos;
                worst = std::min(worst, std::hypot(q.x - x, q.z - z) - r - .7 * w.w);
            }
            in.forward = false;
            printf("  pinned against a tree: orb sinks in at most %.2f m\n", -worst);
            ck("does not go through a tree", worst > -.15);
        }
        {
            clear();
            auto h = orbs[0];
            for (auto e : orbs)
                if (E.getOrb(e).body >= 0 && std::abs(E.getOrb(e).radius - .8) < .05) h = e;
            put(h, X0, Z0, 0);
            start(X0, Z0 + 3);
            walk(h, 2.5, false);
            t.setRotation(0, 0, 0);
            g.snap("OrbPushing_push1");
            for (int i = 0; i < 600; i++) c->sMovement(dt);
            auto& b = P.bodies()[E.getOrb(h).body];
            ck("gets back up after a push", (b.orientation * glm::vec3(0, 1, 0)).y > .98);
        }
        c.reset();
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
