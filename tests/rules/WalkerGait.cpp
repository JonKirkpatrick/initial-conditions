/**
 * @file WalkerGait.cpp
 * @brief How the walker puts its feet down: on slopes, turning, running and jumping, at several frame rates.
 */

#include "environment/Walker.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
using namespace std;

int bad = 0;

void ck(const string& name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name.c_str());
    bad += !ok;
}

/// As in walker.glb.
Walker::Frame frame()
{
    Walker::Frame f;
    for (int side = 0; side < 2; ++side)
    {
        const float x = side == 0 ? -0.42f : 0.42f;
        f.joints[Walker::ThighL + side] = {x, 0.84f, 0};
        f.joints[Walker::ShinL + side]  = {x, 0.50f, 0.31f};
        f.joints[Walker::FootL + side]  = {x, 0.15f, -0.05f};
        f.joints[Walker::GunL + side]   = {x * 1.43f, 1.22f, -0.04f};
    }
    return f;
}

/// A walker on ground that rises to the north, facing there.
struct Try
{
    float fps;
    Walker::World world;
    Walker w;
    float slip = 0, gap = 0, sunk = 0, highest = 0, lowest = 1e9f; // Metres
    float jerk = 0;     // Most that the body moves up or down in a frame beyond the ground, per second
    bool kneesBack = true, finite = true;
    int steps = 0, lefts = 0;

    static Walker::World land(function<float(float, float)> h)
    {
        Walker::World world;
        world.height = h;
        world.normal = [h](float x, float z)
        {
            const float e = 0.05f;
            return glm::normalize(glm::vec3(h(x - e, z) - h(x + e, z), 2 * e, h(x, z - e) - h(x, z + e)));
        };
        return world;
    }

    Try(float fps, function<float(float, float)> h)
        : fps(fps), world(land(h)), w(frame(), {0, 0, 0}, {0, -1}, world)
    {
    }

    void go(const Walker::Wish& wish, float seconds)
    {
        for (int i = 0; i < int(seconds * fps); ++i)
        {
            const auto before = w.m_legs;
            w.update(wish, world, 1 / fps);
            for (int s = 0; s < 2; ++s)
            {
                const auto& leg = w.m_legs[s];
                if (!leg.swings && !before[s].swings && glm::distance(leg.foot, before[s].foot) < 0.3f)
                    slip = max(slip, glm::distance(leg.foot, before[s].foot));
                const auto& foot = w.joints()[Walker::FootL + s];
                const glm::vec3 sole = foot.position - foot.rotation * glm::vec3(0, 0.15f, 0);
                if (!w.isInAir()) gap = max(gap, glm::distance(sole, leg.foot));
                sunk = max(sunk, world.height(leg.foot.x, leg.foot.z) - leg.foot.y);

                const auto& hip = w.joints()[Walker::ThighL + s].position;
                const auto& knee = w.joints()[Walker::ShinL + s].position;
                const glm::vec3 middle = (hip + foot.position) * 0.5f;
                kneesBack &= glm::dot(glm::vec2(knee.x - middle.x, knee.z - middle.z), w.heading()) < 0.02f;
                finite &= isfinite(knee.x + knee.y + foot.position.x + foot.rotation.w);
            }
            const float up = w.position().y - world.height(w.position().x, w.position().z);
            highest = max(highest, up);
            lowest = min(lowest, up);
            for (auto& step : w.steps()) ++steps, lefts += step.isLeft;
        }
    }
    void fresh() { slip = gap = sunk = highest = 0, lowest = 1e9f, steps = lefts = 0; }
};

int main()
{
    const auto flat = [](float, float) { return 0.0f; };
    const Walker::Wish stand, ahead{.way = {0, 1}}, run{.way = {0, 1}, .run = true};

    for (float fps : {30.f, 60.f, 144.f, 400.f})
    {
        const string at = " at " + to_string(int(fps)) + " fps";
        Try t(fps, flat);
        t.go(stand, 1);
        ck("stands still" + at, t.w.isResting() && t.steps == 0 && t.gap < 0.002f);

        t.go(ahead, 1.5f);
        t.fresh();
        t.go(ahead, 3);
        const float walked = glm::length(t.w.velocity());
        printf("  walks %.2f m/s, %d steps, slip %.4f, gap %.3f, sunk %.3f m\n", walked, t.steps, t.slip, t.gap, t.sunk);
        ck("walks at its speed, one foot after the other" + at, abs(walked - 3.5f) < 0.05f && t.steps >= 13 && t.steps <= 15 && abs(2 * t.lefts - t.steps) <= 1);
        ck("feet that are down do not slide" + at, t.slip < 1e-4f);
        ck("legs reach their feet in a walk" + at, t.gap < 0.02f && t.sunk < 0.001f);

        t.go(run, 1.5f);
        t.fresh();
        t.go(run, 3);
        printf("  runs %.2f m/s, %d steps, gap %.3f m\n", glm::length(t.w.velocity()), t.steps, t.gap);
        ck("runs at its speed" + at, abs(glm::length(t.w.velocity()) - 8) < 0.1f && t.steps >= 15 && t.steps <= 17);
        ck("feet hold and are reached in a run" + at, t.slip < 1e-4f && t.gap < 0.06f);

        t.go(stand, 2);
        ck("comes to rest with its feet below it" + at, t.w.isResting() && glm::distance(t.w.restingPlace(0), {t.w.m_legs[0].foot.x, t.w.m_legs[0].foot.z}) < 0.11f);

        t.fresh();
        t.go({.facing = {1, 0}}, 2);
        printf("  turned on the spot in %d steps, gap %.3f\n", t.steps, t.gap);
        ck("turns on the spot by stepping" + at, t.w.heading().x > 0.999f && t.steps >= 2 && t.steps <= 14 && t.gap < 0.05f && t.w.isResting());

        t.fresh();
        t.go({.facing = {1, 0}, .jump = true}, 0.4f);
        const bool flew = t.w.isInAir();
        t.go({.facing = {1, 0}, .jump = true}, 2);
        printf("  jumped %.2f m high\n", t.highest);
        ck("jumps once, and lands on both feet" + at, flew && !t.w.isInAir() && t.highest > 1 && t.highest < 1.4f && t.w.isResting() && t.steps >= 2);

        for (const glm::vec2 way : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, -1), glm::normalize(glm::vec2(1, 1))})
        {
            Try s(fps, flat);
            s.go({.way = way, .run = true}, 3);
            const glm::vec2 went = glm::normalize(glm::vec2(s.w.position().x, -s.w.position().z));
            printf("  way %.1f %.1f: %.1f m, gap %.3f\n", way.x, way.y, glm::length(s.w.position()), s.gap);
            ck("goes to the sides and back" + at, glm::dot(went, way) > 0.95f && s.gap < 0.12f && s.slip < 1e-4f && s.kneesBack);
        }

        for (float degrees : {15.f, 30.f, -15.f, -30.f})
        {
            const float rise = tan(glm::radians(degrees));
            for (const auto& wish : {ahead, run})
            {
                Try s(fps, [=](float, float z) { return -z * rise; });
                s.go(stand, 0.5f);
                s.go(wish, 3);
                printf("  %3.0f degrees, %s: %.1f m, gap %.3f, body %.2f to %.2f m\n", degrees, wish.run ? "run" : "walk",
                       -s.w.position().z, s.gap, s.lowest, s.highest);
                ck("goes up and down slopes" + at, -s.w.position().z > 8 && s.gap < 0.2f && s.slip < 1e-4f && s.kneesBack && s.finite && s.highest < 0.35f && s.lowest > -0.4f && !s.w.isInAir());
            }
        }

        Try b(fps, [](float x, float z) { return 0.25f * sin(x * 1.7f) * cos(z * 1.3f) + 0.4f * sin(z * 0.4f); });
        for (int i = 0; i < 8; ++i) b.go({.way = {0, 1}, .facing = {sin(i * 0.9f), -cos(i * 0.9f)}, .run = i % 2 == 1}, 1);
        printf("  bumps: gap %.3f, sunk %.3f, body %.2f to %.2f m\n", b.gap, b.sunk, b.lowest, b.highest);
        ck("copes with bumps and turns" + at, b.finite && b.kneesBack && b.slip < 1e-4f && b.gap < 0.3f && b.sunk < 0.01f);

        Try cliff(fps, [](float, float z) { return z < -10 ? -4.0f : 0.0f; });
        cliff.go(run, 1.9f);
        const bool falls = cliff.w.isInAir();
        cliff.go(run, 1.5f);
        printf("  ledge: in the air %d, then %d, at %.2f m, %.1f m/s\n", falls, cliff.w.isInAir(), cliff.w.position().y, glm::length(cliff.w.velocity()));
        ck("falls off a ledge and runs on" + at, falls && !cliff.w.isInAir() && abs(cliff.w.position().y + 4) < 0.2f && glm::length(cliff.w.velocity()) > 7);

        Try wall(fps, [](float, float z) { return z < -5 ? (-z - 5) * 2.0f : 0.0f; });
        wall.go(run, 4);
        ck("does not climb what is too steep" + at, -wall.w.position().z < 6 && !wall.w.isInAir());

        Try beach(fps, [](float, float z) { return z * 0.2f; });
        beach.world.seaLevel = -1;
        beach.go(run, 6);
        const float deep = -1 - beach.w.position().y;
        beach.go({.way = {0, -1}}, 3);
        printf("  waded in to %.2f m, back to %.2f m\n", deep, -1 - beach.w.position().y);
        ck("wades in, no deeper than it should, and back out" + at, deep > 0.6f && deep < 0.9f && -1 - beach.w.position().y < deep - 0.4f);
    }
    return bad != 0;
}
