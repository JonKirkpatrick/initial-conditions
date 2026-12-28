/**
 * @file OrbCollisions.cpp
 * @brief Orbs against the ground, each other, props and the player.
 */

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
auto flat = [](float, float)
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

void run(OrbPhysics& o, float s, const CollisionWorld& w, OrbPhysics::GroundQuery g = flat, OrbPhysics::Player p = far_)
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

int main(int ac, char** av)
{
    setvbuf(stdout, 0, _IOLBF, 0);
    bool big = ac > 1;
    CollisionWorld w;
    {
        OrbPhysics o;
        o.add(B(0, 5, 0, 1));
        float top = 0;
        bool hit = false;
        for (int i = 0; i < 600; i++)
        {
            o.update(1 / 60.f, flat, w, far_);
            auto& b = o.bodies()[0];
            if (b.velocity.y > 0) hit = true;
            if (hit) top = max(top, (float)b.position.y);
        }
        auto& b = o.bodies()[0];
        printf("  bounced to %.2f, rests at %.3f asleep %d\n", top, b.position.y, b.asleep);
        ck(b.asleep && abs(b.position.y - 1) < .03 && top > 1.8 && top < 2.6, "drops, bounces, settles, sleeps");
    }
    {
        OrbPhysics o;
        o.settings.gravity = 0;
        o.settings.grip = 0;
        auto a = B(0, 5, 0, 1), b = B(4, 5, 0, 1);
        a.velocity = {5, 0, 0};
        o.add(a);
        o.add(b);
        run(o, 1.5, w);
        auto& v = o.bodies();
        float p = v[0].velocity.x + v[1].velocity.x;
        printf("  after: %.2f %.2f\n", v[0].velocity.x, v[1].velocity.x);
        ck(abs(p - 5) < .01 && abs((v[1].velocity.x - v[0].velocity.x) - 5 * .55) < .05,
           "head-on keeps momentum and restitution");
    }
    {
        OrbPhysics o;
        o.add(B(0, 1, 0, 1));
        run(o, 2, w);
        auto a = B(-6, 1, 0, 1);
        a.velocity = {8, 0, 0};
        o.add(a);
        run(o, .9, w);
        ck(!o.bodies()[0].asleep || o.bodies()[0].position.x > X + .2, "moving orb wakes a sleeping one");
    }
    {
        auto hill = [](float x, float)
        {
            float s = .1f;
            return OrbPhysics::Ground{(x - (float)X) * s, glm::normalize(glm::vec3(-s, 1, 0))};
        };
        auto steep = [](float x, float)
        {
            float s = .6f;
            return OrbPhysics::Ground{(x - (float)X) * s, glm::normalize(glm::vec3(-s, 1, 0))};
        };
        OrbPhysics o, q;
        o.add(B(0, 1.05, 0, 1));
        q.add(B(0, 1.2, 0, 1));
        run(o, 5, w, hill);
        run(q, 3, w, steep);
        printf("  gentle moved %.3f, steep moved %.2f\n", o.bodies()[0].position.x - X, q.bodies()[0].position.x - X);
        ck(o.bodies()[0].asleep && abs(o.bodies()[0].position.x - X) < .6, "rests on gentle slope");
        ck(q.bodies()[0].position.x < X - 1, "slides down steep slope");
    }
    {
        OrbPhysics o;
        auto a = B(-5, 1, 0, .5f);
        a.velocity = {12, 0, 0};
        o.add(a);
        OrbPhysics::Player p{{X, 0, Z}, .65f, 1.95f};
        double mn = 1e9;
        for (int i = 0; i < 180; i++)
        {
            o.update(1 / 60.f, flat, w, p);
            auto q = o.bodies()[0].position;
            mn = min(mn, hypot(q.x - X, q.z - Z));
        }
        printf("  nearest to player axis %.2f\n", mn);
        ck(mn > 1.0, "bounces off the player");
    }
    {
        OrbPhysics o;
        o.add(B(0, 1, 0, 1));
        o.add(B(0, 1, 0, 1));
        run(o, 3, w);
        ck(overlap(o) < .05 && isfinite(o.bodies()[0].position.x), "coincident orbs separate");
    }
    {
        OrbPhysics o;
        auto a = B(0, 40, 0, .2f);
        a.velocity = {0, -200, 0};
        o.add(a);
        run(o, 11, w);
        ck(abs(o.bodies()[0].position.y - .2) < .03, "very fast small orb does not tunnel the ground");
    }
    {
        OrbPhysics o;
        o.add(B(0, 1, 0, 1));
        o.add(B(5, 1, 0, 1));
        o.add(B(9, 1, 0, 1));
        run(o, .1, w);
        o.remove(0);
        ck(o.bodies().size() == 2 && o.bodies()[0].position.x > X + 8, "remove");
        run(o, 1, w);
    }
    {
        OrbPhysics a, b;
        mt19937 g(3);
        auto u = [&](double l, double h)
        {
            return uniform_real_distribution<double>(l, h)(g);
        };
        for (int i = 0; i < 1500; i++)
        {
            auto c = B(u(-15, 15), u(1, 30), u(-15, 15), u(.2, 1.2));
            a.add(c);
            b.add(c);
        }
        omp_set_num_threads(1);
        run(a, 2, w);
        omp_set_num_threads(7);
        run(b, 2, w);
        bool s = true;
        for (int i = 0; i < 1500; i++) s &= a.bodies()[i].position == b.bodies()[i].position;
        ck(s, "same result on 1 and 7 threads");
    }
    {
        OrbPhysics o;
        mt19937 g(5);
        auto u = [&](double l, double h)
        {
            return uniform_real_distribution<double>(l, h)(g);
        };
        for (int i = 0; i < 200; i++) o.add(B(u(-5, 5), 5 + i * .15, u(-5, 5), u(.2, 1.2)));
        float t = 0;
        while (t < 40)
        {
            run(o, 1, w);
            t++;
            int aw = 0;
            for (auto& b : o.bodies()) aw += !b.asleep;
            if (!aw) break;
        }
        int aw = 0;
        double low = 1e9;
        for (auto& b : o.bodies())
        {
            aw += !b.asleep;
            low = min(low, b.position.y - b.groundRadius);
        }
        printf("  200 dropped: %d awake after %.0f s, overlap %.3f, lowest %.3f\n", aw, t, overlap(o), low);
        ck(aw == 0 && overlap(o) < .15 && low > -.05, "200 dropped orbs settle and all sleep");
    }
    {
        CollisionWorld p;
        CollisionWorld::Shape s;
        s.outline = {{X - 1, Z - 1}, {X - 1, Z + 1}, {X + 1, Z + 1}, {X + 1, Z - 1}};
        {
            float a = 0;
            for (int k = 0; k < 4; k++)
            {
                auto q = s.outline[k], r = s.outline[(k + 1) % 4];
                a += q.x * r.y - r.x * q.y;
            }
            if (a < 0) reverse(s.outline.begin(), s.outline.end());
        }
        s.margin = 0;
        s.bottom = -.3f;
        s.top = 2;
        p.m_props.push_back(s);
        p.forEachCell(glm::vec2(X - 1, Z - 1), glm::vec2(X + 1, Z + 1), [&](uint64_t c) { p.m_cells[c].push_back(0); });
        OrbPhysics o;
        mt19937 g(8);
        auto u = [&](double l, double h)
        {
            return uniform_real_distribution<double>(l, h)(g);
        };
        double deep = 0;
        for (int i = 0; i < 60; i++)
        {
            double a = u(0, 6.28);
            auto c = B(8 * cos(a), u(1, 3), 8 * sin(a), u(.2, 1.2));
            c.velocity = glm::vec3(-cos(a), .2, -sin(a)) * (float)u(3, 28);
            o.add(c);
        }
        o.add(B(0, 6, 0, .5f));
        for (int i = 0; i < 600; i++)
        {
            o.update(1 / 60.f, flat, p, far_);
            for (auto& b : o.bodies())
            {
                glm::dvec3 q = b.position - glm::dvec3(X, 0, Z);
                glm::dvec3 n = glm::clamp(q, glm::dvec3(-1, -.3, -1), glm::dvec3(1, 2, 1));
                deep = max(deep, b.radius - glm::distance(q, n));
            }
        }
        printf("  props: deepest %.3f\n", deep);
        ck(deep < .3, "orbs thrown at a box prop stay out of it");
    }

    auto slope = [](float s)
    {
        return [s](float x, float)
        {
            return OrbPhysics::Ground{(x - (float)X) * s, glm::normalize(glm::vec3(-s, 1, 0))};
        };
    };
    {
        OrbPhysics o;
        o.settings.rollDrag = 0;
        auto a = B(0, 1, 0, 1);
        a.velocity = {7, 0, 0};
        o.add(a);
        run(o, 3, w);
        auto& b = o.bodies()[0];
        printf("  slid at 7, now %.3f (theory 5), spin %.3f %.3f %.3f\n", b.velocity.x, b.spin.x, b.spin.y, b.spin.z);
        ck(abs(b.velocity.x - 5) < .05 && abs(b.spin.z + b.velocity.x) < .05,
           "sliding turns into rolling at 5/7 speed");
    }
    {
        OrbPhysics o;
        o.settings.rollDrag = 0;
        float s = .3f, th = atan(s);
        auto a = B(0, 1 / cos(th), 0, 1);
        o.add(a);
        run(o, 2, w, slope(s));
        auto& b = o.bodies()[0];
        float v = glm::length(b.velocity), t = 9.81 * sin(th) * 5 / 7 * 2;
        printf("  downhill %.3f, theory %.3f\n", v, t);
        ck(abs(v - t) < .05 * t, "rolls downhill at 5/7 g sin");
    }
    {
        bool ok = true;
        for (float s : {.12f, .22f})
        {
            for (float r : {.2f, 1.5f})
            {
                OrbPhysics o;
                auto a = B(0, r / cos(atan(s)), 0, r);
                o.add(a);
                run(o, 6, w, slope(s));
                auto& b = o.bodies()[0];
                printf("  slope %.2f r %.1f: moved %.3f asleep %d\n", s, r, b.position.x - X, b.asleep);
                ok &= s < .15 ? b.asleep && abs(b.position.x - X) < .05 : b.position.x < X - 1;
            }
        }
        ck(ok, "rolling drag holds below 0.15, lets go above");
    }
    {
        OrbPhysics o;
        auto a = B(0, .8, 0, .8f);
        a.velocity = {6, 0, 0};
        o.add(a);
        double turn = 0;
        auto last = o.bodies()[0].orientation;
        double x0 = 0;
        bool c0 = false;
        for (int i = 0; i < 900; i++)
        {
            o.update(1 / 120.f, flat, w, far_);
            auto& b = o.bodies()[0];
            if (i == 120)
            {
                x0 = b.position.x;
                c0 = true;
                turn = 0;
            }
            auto d = b.orientation * glm::conjugate(last);
            turn += 2 * asin(min(1.f, glm::length(glm::vec3(d.x, d.y, d.z))));
            last = b.orientation;
        }
        auto& b = o.bodies()[0];
        printf("  rolled %.2f m, turned %.2f m worth, asleep %d after %.1f m\n", b.position.x - x0, turn * .8, b.asleep,
               b.position.x - X);
        ck(b.asleep && abs(b.position.x - x0 - turn * .8) < .05, "turns exactly as far as it travels, then stops");
    }
    {
        vector<OrbPart> P = {
            {{0, 0, 0}, glm::mat3(1)}, {{.35, .35, -.78}, glm::mat3(.22f)}, {{-.35, .35, -.78}, glm::mat3(.22f)}};
        vector<OrbPart> H = {{{0, 0, 0}, glm::mat3(1)},
                             {{0, .9, 0}, glm::mat3(glm::vec3(.2, 0, 0), glm::vec3(0, .6, 0), glm::vec3(0, 0, .7))}};
        double deep = 0, high = 0;
        int aw = 0;
        for (auto* ps : {&P, &H})
        {
            OrbPhysics o;
            mt19937 g(4);
            auto u = [&](double l, double h)
            {
                return uniform_real_distribution<double>(l, h)(g);
            };
            for (int i = 0; i < 200; i++)
            {
                auto a = B(i * 8, 2, 0, u(.2, 1.5));
                a.radius = .1f;
                a.parts = ps;
                a.velocity = glm::vec3(u(-9, 9), 0, u(-9, 9));
                a.orientation = glm::normalize(glm::quat(u(-1, 1), u(-1, 1), u(-1, 1), u(-1, 1)));
                o.add(a);
            }
            double dm = 0;
            for (int i = 0; i < 1800; i++)
            {
                o.update(1 / 60.f, flat, w, far_);
                if (i > 300)
                    for (auto& b : o.bodies())
                    {
                        double lo = 0;
                        for (auto& p : *ps)
                        {
                            for (int k = 0; k < 1; k++)
                            {
                                glm::vec3 d = glm::conjugate(b.orientation) * glm::vec3(0, -1, 0);
                                lo = max(lo, (double)glm::dot(p.centre, d) + glm::length(d * p.semiAxes));
                            }
                        }
                        dm = max(dm, (lo * b.groundRadius - b.position.y) / b.groundRadius);
                    }
            }
            deep = max(deep, dm);
            for (auto& b : o.bodies()) aw += !b.asleep;
            printf("  %s: deepest %.3f radii, awake %d\n", ps == &P ? "eyes" : "hair", dm, aw);
        }
        ck(aw == 0 && deep < .15, "eyes and hair ride over the ground, all settle");
    }
    if (big)
    {
        for (int n : {4000, 20000})
        {
            OrbPhysics o;
            mt19937 g(6);
            double S = sqrt(n) * 3.;
            auto u = [&](double l, double h)
            {
                return uniform_real_distribution<double>(l, h)(g);
            };
            for (int i = 0; i < n; i++) o.add(B(u(-S, S), u(1, 4), u(-S, S), u(.2, 1.5)));
            vector<double> v;
            for (int i = 0; i < 120; i++)
            {
                if (i % 30 == 0) o.toss({X, 0, Z}, 1e9, 10);
                auto t = clk::now();
                o.update(1 / 60.f, flat, w, far_);
                v.push_back(chrono::duration<double, milli>(clk::now() - t).count());
            }
            sort(v.begin(), v.end());
            printf("  %d all awake: %.2f ms median, %.2f worst per 60 Hz frame\n", n, v[60], v.back());
            run(o, 20, w);
            auto t = clk::now();
            run(o, 1, w);
            printf("  %d after settling: %.2f ms per frame, awake %d\n", n,
                   chrono::duration<double, milli>(clk::now() - t).count() / 60, o.awakeCount());
        }
    }
    return bad != 0;
}
