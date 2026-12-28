/**
 * @file OrbRighting.cpp
 * @brief Fallen orbs get up.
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

int main()
{
    setvbuf(stdout, 0, _IOLBF, 0);
    mt19937 g(2);
    auto u = [&](double l, double h)
    {
        return uniform_real_distribution<double>(l, h)(g);
    };
    {
        W w;
        for (int i = 0; i < 300; i++)
        {
            float r = u(.2, 1.5);
            auto b = B(i * 8, 1.3 * r, 0, r);
            b.orientation = glm::normalize(glm::quat(u(-1, 1), u(-1, 1), u(-1, 1), u(-1, 1)));
            if (i < 20) b.orientation = glm::angleAxis(3.14159265f, glm::vec3(1, 0, 0));
            w.add(b);
        }
        double x[300];
        for (int i = 0; i < 300; i++) x[i] = w.o.bodies()[i].position.x;
        w.run(8);
        double mv = 0;
        for (int i = 0; i < 300; i++)
            mv = max(mv, hypot(w.o.bodies()[i].position.x - x[i], w.o.bodies()[i].position.z - Z));
        printf(
            "  300 at random angles, 20 upside down: worst tilt after 8 s %.1f deg, awake %d, moved at most %.2f m\n",
            w.worst(), w.awake(), mv);
        ck(w.worst() < 11 && !w.awake(), "all get up and go to sleep");
    }
    {
        W w;
        w.add(
            [&]
            {
                auto b = B(0, 1, 0, 1);
                b.orientation = glm::angleAxis(3.14f, glm::vec3(0, 0, 1));
                return b;
            }());
        float hi = 0;
        double t = 0, done = 0;
        while (t < 6)
        {
            w.run(1 / 60.f);
            t += 1 / 60.;
            auto& b = w.o.bodies()[0];
            hi = max(hi, (float)b.position.y);
            if (!done && hi > 1.2 && tilt(b) < 10) done = t;
        }
        printf("  upside down 1 m orb: peak %.2f, upright at %.2f s\n", hi, done);
    }
    {
        W w;
        w.g = [](float x, float)
        {
            float s = .12f;
            return OrbPhysics::Ground{(x - (float)X) * s, glm::normalize(glm::vec3(-s, 1, 0))};
        };
        for (int i = 0; i < 40; i++)
        {
            auto b = B(0, 1.05, i * 4, 1);
            b.orientation = glm::angleAxis((float)u(.8, 3.1), glm::normalize(glm::vec3(u(-1, 1), 0, u(-1, 1))));
            w.add(b);
        }
        w.run(10);
        double m = 0;
        for (auto& b : w.o.bodies()) m = max(m, abs(b.position.x - X));
        printf("  on a slope: worst tilt %.1f, awake %d, moved %.2f m\n", w.worst(), w.awake(), m);
        ck(w.worst() < 11 && !w.awake() && m < 4, "rights itself on a slope");
    }
    {
        W w;
        auto b = B(0, 1, 0, 1);
        b.velocity = {9, 0, 0};
        w.add(b);
        w.run(1.5);
        bool free = !w.o.bodies()[0].holdsAttitude && glm::length(w.o.bodies()[0].spin) > 1;
        w.run(15);
        ck(free && w.worst() < 11 && !w.awake(), "rolls freely first, gets up after");
    }
    {
        W w;
        for (int i = 0; i < 200; i++)
        {
            auto b = B(u(-5, 5), 5 + i * .15, u(-5, 5), u(.2, 1.2));
            b.orientation = glm::normalize(glm::quat(u(-1, 1), u(-1, 1), u(-1, 1), u(-1, 1)));
            w.add(b);
        }
        for (int t = 5; t <= 60; t += 5)
        {
            w.run(5);
            if (t % 15 == 0 || t == 5)
                printf("  pile of 200 after %d s: %d awake, %d fallen\n", t, w.awake(), w.over(11));
        }
        ck(w.awake() == 0 && w.over(11) == 0, "a pile gets up and calms down");
    }
    return bad != 0;
}
