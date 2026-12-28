/**
 * @file OrbBouncing.cpp
 * @brief Every kind of orb gets where it wants to go.
 */

#include "environment/OrbBehaviour.cpp"
#include "environment/OrbFlight.cpp"
#include "environment/OrbSwimming.cpp"
#include "environment/OrbMovement.cpp"
#include "ecs/ComponentTypes.hpp"
#include "environment/OrbPhysics.h"
#include "environment/CollisionWorld.cpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <map>
#include <random>
#include <string>
#include <vector>
#include <omp.h>
using namespace std;
using clk = chrono::steady_clock;
int bad = 0;

void ck(bool ok, const char* n)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", n);
    bad += !ok;
}

const double X = 10400, Z = 9700;
OrbPhysics::Player far_{{0, -1000, 0}, .65f, 1.95f};
auto level = [](float, float)
{
    return OrbPhysics::Ground{0, {0, 1, 0}};
};

OrbBody B(double x, double y, double z, float r)
{
    OrbBody b;
    b.position = {X + x, y, Z + z};
    b.radius = b.groundRadius = r;
    b.playerRadius = r * 1.15f;
    b.inverseMass = 1 / (r * r);
    return b;
}

void run(OrbPhysics& o, float s, const CollisionWorld& w, OrbPhysics::GroundQuery g = level,
         OrbPhysics::Player p = far_)
{
    for (int i = 0; i < s * 60; i++) o.update(1 / 60.f, g, w, p);
}

double overlap(OrbPhysics& o)
{
    double m = 0;
    auto& b = o.bodies();
    for (size_t i = 0; i < b.size(); i++)
        for (size_t j = i + 1; j < b.size(); j++)
            m = max(m, b[i].radius + b[j].radius - glm::distance(b[i].position, b[j].position));
    return m;
}

vector<OrbPart> PP = {
    {{0, 0, 0}, glm::mat3(1)}, {{.35, .35, -.78}, glm::mat3(.22f)}, {{-.35, .35, -.78}, glm::mat3(.22f)}};

float tilt(OrbBody& b)
{
    return glm::degrees(acos(glm::clamp((b.orientation * glm::vec3(0, 1, 0)).y, -1.f, 1.f)));
}

struct W
{
    OrbPhysics o;
    OrbBehaviour h;
    vector<COrb> c;
    OrbMovement mv{.rest = 3000};
    float sea = -1000;
    CollisionWorld w;
    OrbPhysics::GroundQuery g = level;

    void add(OrbBody b)
    {
        b.parts = &PP;
        b.radius = b.groundRadius;
        o.add(b);
        c.emplace_back(b.groundRadius);
        c.back().trip.restTime = 1e6;
    }

    void run(float s)
    {
        for (int i = 0; i < s * 60; i++)
        {
            for (size_t k = 0; k < c.size(); k++)
                h.update(
                    o, k, c[k], mv,
                    {g, sea, w,
                     OrbPhysics::Water{[](float, float)
                                       { return OrbPhysics::Water::Surface{-1e6f, {0, 1, 0}, {0, 0, 0}}; }, -1e6f}},
                    1 / 60.f);
            o.update(1 / 60.f, g, w, far_);
        }
    }

    int awake()
    {
        int n = 0;
        for (auto& b : o.bodies()) n += !b.asleep;
        return n;
    }

    float worst()
    {
        float m = 0;
        for (auto& b : o.bodies()) m = max(m, tilt(b));
        return m;
    }

    int over(float d)
    {
        int n = 0;
        for (auto& b : o.bodies()) n += tilt(b) > d;
        return n;
    }
};

auto incline = [](float s)
{
    return [s](float x, float)
    {
        return OrbPhysics::Ground{(x - (float)X) * s, glm::normalize(glm::vec3(-s, 1, 0))};
    };
};

struct R
{
    float t, left;
    int push, rolls;
    bool arrived;
    float top, peak;
};

R trip(W& w, const OrbMovement& m, float r, glm::vec2 goal, float limit = 90)
{
    w.mv = m;
    w.mv.rest = 1e5;
    w.o = OrbPhysics();
    w.c.clear();
    float h = w.g(X, Z).height;
    auto b = B(0, h + r * 1.03, 0, r);
    w.add(b);
    w.run(1);
    glm::vec2 G(X + goal.x, Z + goal.y);
    OrbBehaviour::setGoal(w.c[0], G, .5f + r);
    R q{};
    OrbMood last = OrbMood::Bouncing;
    float lp = 1000;
    while (q.t < limit && w.c[0].trip.mood != OrbMood::Resting)
    {
        w.run(1 / 60.f);
        q.t += 1 / 60.f;
        auto& t = w.c[0].trip;
        if (t.sincePush < lp) q.push++;
        lp = t.sincePush;
        if (t.mood == OrbMood::Rolling && last != OrbMood::Rolling) q.rolls++;
        last = t.mood;
        auto& bb = w.o.bodies()[0];
        q.top = max(q.top, glm::length(bb.velocity));
        q.peak = max(q.peak, (float)bb.position.y - w.g(bb.position.x, bb.position.z).height - r);
    }
    auto p = w.o.bodies()[0].position;
    q.left = glm::distance(glm::vec2(p.x, p.z), G);
    q.arrived = q.left < .5 + r + .3;
    return q;
}

int main(int, char** av)
{
    setvbuf(stdout, 0, _IOLBF, 0);
    auto M = loadOrbMovements(av[1]);
    ck(M.size() == 12, "all ten settings load");
    int fl = 0, up = 0, dn = 0, rolled = 0, n = 0;
    for (auto& [name, m] : M)
        if (m.flight == OrbFlight::None)
            for (float r : {.2f, 1.f, 1.5f})
            {
                n++;
                W a, b, c;
                b.g = incline(.27f);
                c.g = incline(-.4f);
                float d = 25 * sqrt(r);
                auto f = trip(a, m, r, {d, 0}), u = trip(b, m, r, {d, 0}), e = trip(c, m, r, {60 * sqrt(r), 0});
                fl += f.arrived;
                up += u.arrived;
                dn += e.arrived;
                rolled += e.rolls > 0;
                if (!f.arrived || !u.arrived || !e.arrived)
                    printf("  %-9s r %.1f flat 25 m: %4.1f s %2d pushes hop %.1f m high left %.1f | up 15 deg: %4.1f s "
                           "left %.1f | down 22 deg 60 m: %4.1f s %d rolls top %.0f m/s left %.1f\n",
                           name.c_str(), r, f.t, f.push, f.peak, f.left, u.t, u.left, e.t, e.rolls, e.top, e.left);
            }
    printf("  arrived of %d: flat %d, up %d, down %d; rolled %d\n", n, fl, up, dn, rolled);
    ck(fl == n, "every kind reaches a goal on the flat");
    ck(up == n, "and uphill");
    ck(dn == n, "and downhill");
    ck(rolled >= 20, "most roll downhill");
    {
        int ok = 0;
        for (int k = 0; k < 20; k++)
        {
            W w;
            w.h.m_rng.seed(k);
            CollisionWorld::Shape s;
            s.outline = {{X + 8, Z - 3}, {X + 8, Z + 3}, {X + 10, Z + 3}, {X + 10, Z - 3}};
            float a = 0;
            for (int k = 0; k < 4; k++)
            {
                auto q = s.outline[k], r = s.outline[(k + 1) % 4];
                a += q.x * r.y - r.x * q.y;
            }
            if (a < 0) reverse(s.outline.begin(), s.outline.end());
            s.margin = 0;
            s.bottom = -.3f;
            s.top = 6;
            w.w.m_props.push_back(s);
            w.w.forEachCell(glm::vec2(X + 8, Z - 3), glm::vec2(X + 10, Z + 3),
                            [&](uint64_t c) { w.w.m_cells[c].push_back(0); });
            auto q = trip(w, M["Wolf"], 1, {20, 0}, 60);
            ok += q.arrived;
        }
        printf("  got around a 6 m wall %d of 20\n", ok);
        ck(ok >= 14, "finds a way around an obstacle");
    }
    {
        W w;
        w.sea = 0;
        w.g = [](float x, float)
        {
            float d = x - (float)X;
            float h = d < 12 ? 1.f : max(-3.f, 1 - (d - 12) * .5f);
            bool f = d < 12 || h <= -3;
            return OrbPhysics::Ground{h, f ? glm::vec3(0, 1, 0) : glm::normalize(glm::vec3(.5, 1, 0))};
        };
        auto q = trip(w, M["Wolf"], 1, {40, 0}, 60);
        auto p = w.o.bodies()[0].position;
        printf("  shore: stopped at %.1f m (water from 14), ground %.2f\n", p.x - X, w.g(p.x, p.z).height);
        ck(p.x - X < 14.5 && q.t < 60, "does not bounce into the sea, and gives up");
    }
    return bad != 0;
}
