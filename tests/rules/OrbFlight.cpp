/**
 * @file OrbFlight.cpp
 * @brief Birds glide and wasps hover.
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

int main(int, char** av)
{
    setvbuf(stdout, 0, _IOLBF, 0);
    auto M = loadOrbMovements(av[1]);
    vector<OrbPart> BP = {{{0, 0, 0}, glm::mat3(glm::vec3(.5, 0, 0), glm::vec3(0, .5, 0), glm::vec3(0, 0, 1))},
                          {{0, 0, 0}, glm::mat3(glm::vec3(2.5, 0, 0), glm::vec3(0, .18, 0), glm::vec3(0, 0, .48))}};
    auto hills = [](float x, float z)
    {
        float a = (x - (float)X) / 40, b = (z - (float)Z) / 55;
        float h = 14 * sin(a) * cos(b);
        glm::vec3 n(-14 * cos(a) * cos(b) / 40, 1, 14 * sin(a) * sin(b) / 55);
        return OrbPhysics::Ground{h, glm::normalize(n)};
    };
    for (string kind : {"Bird", "Wasp"})
        for (int terrain : {0, 1})
        {
            auto mv = M[kind];
            mv.rest = 6;
            int N = 24;
            W w;
            w.g = terrain ? OrbPhysics::GroundQuery(hills) : OrbPhysics::GroundQuery(level);
            w.mv = mv;
            mt19937 g(5);
            auto u = [&](double l, double h)
            {
                return uniform_real_distribution<double>(l, h)(g);
            };
            if (terrain)
            {
                for (int i = 0; i < 400; i++)
                {
                    float px = X + u(-300, 300), pz = Z + u(-300, 300);
                    CollisionWorld::Shape s;
                    s.outline = {{px, pz}};
                    s.margin = .7;
                    float h = hills(px, pz).height;
                    s.bottom = h - .3f;
                    s.top = h + 2.5f;
                    int id = w.w.m_props.size();
                    w.w.m_props.push_back(s);
                    w.w.forEachCell(glm::vec2(px - .7f, pz - .7f), glm::vec2(px + .7f, pz + .7f),
                                    [&](uint64_t c) { w.w.m_cells[c].push_back(id); });
                }
            }
            for (int i = 0; i < N; i++)
            {
                float r = u(.3, 1.2);
                double px = (i % 6) * 18 - 45, pz = (i / 6) * 18 - 27;
                auto b = B(px, w.g(X + px, Z + pz).height + .55 * r, pz, r);
                b.parts = &BP;
                b.radius = r;
                b.playerRadius = 0;
                w.o.add(b);
                w.c.emplace_back(r);
                w.c.back().trip.restTime = u(0, 4);
            }
            long fly = 0, back = 0, still = 0, bankOk = 0, bankN = 0, low = 0, tree = 0, spinInPlace = 0, ground = 0;
            int landings = 0, flights = 0;
            double maxS = 0, minS = 1e9, hi = 0, maxBank = 0, maxTilt = 0, hardest = 0, sumS = 0, far = 0, diveV = 0;
            vector<OrbMood> last(N, OrbMood::Resting);
            vector<int> lt(N);
            vector<double> LT;
            vector<glm::vec2> lh(N, glm::vec2(0, -1));
            vector<int> since(N);
            vector<glm::dvec3> home;
            for (auto& b : w.o.bodies()) home.push_back(b.position);
            int secs = 240;
            for (int f = 0; f < secs * 60; f++)
            {
                vector<float> vy;
                for (auto& b : w.o.bodies()) vy.push_back(b.velocity.y);
                w.run(1 / 60.f);
                for (int i = 0; i < N; i++)
                {
                    auto& b = w.o.bodies()[i];
                    auto m = w.c[i].trip.mood;
                    float G = w.g(b.position.x, b.position.z).height, alt = b.position.y - G;
                    glm::vec2 v = Heading::flat(b.velocity), h = Heading::of(b.orientation);
                    float s = glm::length(v);
                    if (m == OrbMood::Flying && last[i] == OrbMood::Resting) flights++;
                    if (m == OrbMood::Landing) lt[i]++;
                    else
                    {
                        if (lt[i]) LT.push_back(lt[i] / 60.);
                        lt[i] = 0;
                    }
                    if (m == OrbMood::Resting && last[i] == OrbMood::Landing)
                    {
                        landings++;
                        hardest = max(hardest, (double)-vy[i]);
                    }
                    since[i] = m == OrbMood::Flying && b.holdsAttitude ? since[i] + 1 : 0;
                    last[i] = m;
                    if (m == OrbMood::Resting) ground++;
                    if (since[i] > 120)
                    {
                        fly++;
                        float sz = sqrt(b.groundRadius);
                        maxS = max(maxS, (double)s / sz);
                        minS = min(minS, (double)s / sz);
                        sumS += s / sz;
                        hi = max(hi, (double)alt);
                        if (glm::dot(v, h) < -.3) back++;
                        if (s < .4)
                        {
                            still++;
                        }
                        float turn = Heading::angleTo(lh[i], h) * 60;
                        if (s < .4 && abs(turn) > 1) spinInPlace++;
                        glm::vec3 rt = b.orientation * glm::vec3(1, 0, 0);
                        float bank = asin(glm::clamp(-rt.y, -1.f, 1.f));
                        maxBank = max(maxBank, (double)glm::degrees(abs(bank)));
                        if (abs(turn) > .35 && s > 1)
                        {
                            bankN++;
                            bankOk += bank * turn > 0;
                        }
                        if (alt < b.groundRadius) low++;
                        diveV = max(diveV, (double)-b.velocity.y / sz);
                        if (terrain)
                            w.w.forEachPropContact({b.position.x, G + 1, b.position.z}, 1.5f + b.groundRadius * .5f,
                                                   [&](const glm::vec3&, float, float)
                                                   {
                                                       if (alt < 6) tree++;
                                                   });
                    }
                    maxTilt = max(maxTilt, (double)tilt(b));
                    lh[i] = h;
                    far = max(far, glm::distance(b.position, home[i]));
                }
            }
            int asleep = 0;
            for (auto& b : w.o.bodies()) asleep += b.asleep;
            printf("  %s %s: %d flights %d landings, on ground %.0f%%; speed min %.1f mean %.1f max %.1f, dive %.1f "
                   "m/s, highest %.0f m, bank to %.0f deg (into turn %.1f%%)\n    backwards %.1f%%, hovering %.1f%%, "
                   "turning on the spot %.1f%%, near ground %.2f%%, in trees %.2f%%, hardest landing %.1f m/s, tilt to "
                   "%.0f, went %.0f m\n",
                   kind.c_str(), terrain ? "hills+trees" : "flat", flights, landings, 100. * ground / (secs * 60. * N),
                   minS, sumS / fly, maxS, diveV, hi, maxBank, 100. * bankOk / max(bankN, 1L), 100. * back / fly,
                   100. * still / fly, 100. * spinInPlace / fly, 100. * low / fly, 100. * tree / fly, hardest, maxTilt,
                   far);
            sort(LT.begin(), LT.end());
            printf("    landing takes %.1f s, 95%% %.1f, longest %.1f\n", LT[LT.size() / 2], LT[LT.size() * 95 / 100],
                   LT.back());
            ck(LT[LT.size() * 95 / 100] < 12, "lands promptly");
            ck(landings >= flights - N && landings > N, "lands after flying");
            ck(low < fly * .002, "stays off the ground");
            ck(tree < fly * .01, "stays out of trees");
            if (kind == "Bird")
            {
                ck(back == 0 && minS > 2, "always glides forward");
                ck(bankOk > bankN * .95 && maxBank > 25 && maxBank < 60, "banks into its turns");
            }
            else
            {
                ck(back > fly * .03, "backs up");
                ck(still > fly * .03 && spinInPlace > 0, "hovers, and turns on the spot");
            }
        }
    return bad != 0;
}
