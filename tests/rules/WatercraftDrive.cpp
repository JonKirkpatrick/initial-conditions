/**
 * @file WatercraftDrive.cpp
 * @brief How the watercraft floats, drives, dives, leaps and runs aground, at several frame rates.
 */

#include "environment/Heading.h"
#include "environment/Watercraft.h"
#include <algorithm>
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

/// About as in watercraft.glb.
Watercraft::Frame frame()
{
    Watercraft::Frame f{};
    f.propeller = {0, -.13f, 1.45f}, f.rudder = {0, -.13f, 1.6f};
    f.planes[0] = {-.42f, -.1f, -.9f}, f.planes[1] = {.42f, -.1f, -.9f};
    f.yoke = {0, .375f, -.61f}, f.column = {0, .495f, -.45f}, f.canopy = {.675f, .347f, 0}, f.seat = {0, .01f, -.03f};
    return f;
}

struct Try
{
    float fps, time = 0, waves;
    Vehicle::World world;
    Watercraft b;
    float highest = -1e9f, deepest = 0, tilt = 0, air = 0, fastest = 0, jolt = 0, under = 0;
    int splashes = 0, rings = 0;
    bool finite = true;

    static Vehicle::World make(Try* t, function<float(float, float)> land)
    {
        Vehicle::World world;
        world.height = land;
        world.normal = [land](float x, float z)
        {
            const float e = .05f;
            return glm::normalize(glm::vec3(land(x - e, z) - land(x + e, z), 2 * e, land(x, z - e) - land(x, z + e)));
        };
        world.seaLevel = 0;
        world.sea = [t](float x, float z) -> Vehicle::Sea
        {
            const float k = .5f, phase = k * z + 2.2f * t->time;
            return {t->waves * sin(phase), {0, t->waves * 2.2f * cos(phase), -t->waves * 2.2f * sin(phase)}};
        };
        return world;
    }
    Try(float fps, float waves = 0, function<float(float, float)> land = [](float, float) { return -4.5f; }, glm::vec3 at = {})
        : fps(fps), waves(waves), world(make(this, land)), b(frame(), at, {0, -1}, world) {}
    Try(const Try&) = delete;

    void go(const Vehicle::Wish& wish, float seconds)
    {
        for (int i = 0; i < int(seconds * fps); ++i)
        {
            const auto last = b.position();
            time += 1 / fps;
            b.update(wish, world, 1 / fps);
            const auto p = b.position();
            tilt = max(tilt, glm::degrees(acos(min((b.body().rotation * glm::vec3(0, 1, 0)).y, 1.f))));
            highest = max(highest, p.y);
            deepest = max(deepest, b.depth());
            fastest = max(fastest, glm::length(b.velocity()));
            jolt = max(jolt, glm::distance(last, p) * fps);
            air += b.isInAir() / fps;
            under += b.m_isUnder / fps;
            for (auto& s : b.stirs()) (s.isSplash ? splashes : rings)++;
            finite &= isfinite(p.x + p.y + p.z + b.m_pitch + b.m_roll);
        }
    }
    void fresh() { tilt = air = fastest = jolt = deepest = under = 0, highest = -1e9f, splashes = rings = 0; }
    float speed() { return glm::length(glm::vec2(b.velocity().x, b.velocity().z)); }
};

int main()
{
    const Vehicle::Wish coast, gas{.way = {0, 1}}, back{.way = {0, -1}}, halt{.stop = true}, dive{.dive = true}, diveOn{.way = {0, 1}, .dive = true};
    for (float fps : {30.f, 60.f, 144.f, 400.f})
    {
        const string at = " at " + to_string(int(fps)) + " fps";
        {
            Try t(fps);
            t.go(halt, 4);
            ck("floats on its waterline" + at, abs(t.b.position().y) < .02f && t.b.isResting() && t.tilt < 1 && t.b.canLeave());
            t.go(gas, 2);
            const float after2 = t.speed();
            t.go(gas, 8);
            printf("  %.1f m/s after 2 s, %.1f after 10 s; %d rings, %d splashes, tilt %.0f\n", after2, t.speed(), t.rings, t.splashes, t.tilt);
            ck("speeds up straight ahead" + at, after2 > 6 && t.speed() > 11 && t.speed() < 13.5f && abs(t.b.position().x) < .1f && t.tilt < 12);
            ck("leaves a wake and spray" + at, t.rings > 100 && t.splashes > 50);
            const auto from = t.b.position();
            t.go(halt, 6);
            printf("  stops in %.1f m\n", glm::distance(from, t.b.position()));
            ck("stops for its driver to get out" + at, t.b.canLeave() && t.b.isResting() && glm::distance(from, t.b.position()) < 12);
            t.go(back, 4);
            ck("goes backwards" + at, t.b.velocity().z > 2 && t.speed() < 4.5f);
        }
        for (float side : {-1.f, 1.f})
        {
            Try t(fps);
            t.go(gas, 3);
            t.go({.way = {side, 1}}, .8f);
            ck("turns the way it is steered, and leans into it" + at, t.b.heading().x * side > .3f && t.b.m_roll * side > .15f);
            t.fresh();
            t.go({.way = {side, 1}}, 6);
            printf("  in a bend: %.1f m/s, tilt %.0f\n", t.speed(), t.tilt);
            ck("stays upright in a bend" + at, t.tilt < 40 && t.finite && t.speed() > 6);
        }
        {
            Try t(fps, .6f);
            t.go(halt, 12);
            const float drift = glm::length(glm::vec2(t.b.position().x, t.b.position().z));
            printf("  in waves: tilt %.0f, up to %.2f m, drifts %.2f m, %.2f s in the air\n", t.tilt, t.highest, drift, t.air);
            ck("rides the waves, and stays where it was left" + at, t.highest > .4f && t.highest < 1 && t.tilt > 5 && t.tilt < 40 && drift < 2.5f && t.air < .2f);
            t.fresh();
            t.go(gas, 10);
            printf("  against them: %.1f m/s, up to %.2f m, tilt %.0f, %.1f s in the air\n", t.speed(), t.highest, t.tilt, t.air);
            ck("drives through waves" + at, t.finite && t.fastest < 20 && t.highest < 3 && t.tilt < 50 && t.speed() > 6);
        }
        {
            Try t(fps);
            t.go(diveOn, 3);
            printf("  after 3 s: %.2f m deep, %.1f m/s, pitch %.2f\n", t.b.depth(), t.speed(), t.b.m_pitch);
            ck("dives" + at, t.b.depth() > 1.5f && t.b.m_isUnder && !t.b.canLeave());
            t.go(diveOn, 3);
            ck("levels off, slower than above" + at, abs(t.b.depth() - 3) < .15f && abs(t.b.m_pitch) < .1f && t.speed() < 8.6f && t.speed() > 5);
            t.go(coast, 5);
            ck("floats back up when let go" + at, abs(t.b.depth()) < .1f && t.air == 0);
        }
        {
            Try t(fps);
            t.go(dive, 21);
            const float still = t.b.depth();
            t.go(dive, 6);
            printf("  %.1f s below; %.2f m deep when it ran out, up to %.2f m after\n", t.under, still, t.b.depth());
            ck("comes up by itself when its air runs out" + at, still > 1 && t.under > 19 && t.under < 24 && t.b.m_air > 1);
            t.go(coast, 4);
            ck("takes in new air" + at, t.b.air() > 19);
            t.go(dive, 3);
            ck("and dives again" + at, t.b.depth() > 1.5f);
        }
        {
            Try t(fps);
            t.go(diveOn, 5);
            t.fresh();
            t.go({.way = {0, 1}, .jump = true}, 1);
            t.go(gas, 3);
            printf("  leaps %.2f m high, %.2f s in the air, tilt %.0f, %d splashes\n", t.highest, t.air, t.tilt, t.splashes);
            ck("leaps out of the water" + at, t.highest > 1.2f && t.highest < 4 && t.air > .7f && t.splashes > 1);
            t.go(coast, 3);
            ck("and settles again" + at, abs(t.b.depth()) < .1f && abs(t.b.m_pitch) < .05f && abs(t.b.m_roll) < .05f);
            t.fresh();
            t.go({.jump = true}, 2);
            ck("does not leap from the surface" + at, t.air == 0);
        }
        for (float speedUp : {1.f, 6.f})
        {
            Try t(fps, .15f, [](float, float z) { return -(z + 60) * .1f - 1.f > -4.5f ? -(z + 60) * .1f - 1.f : -4.5f; }, {0, 0, speedUp > 2 ? 0.f : -50.f});
            t.go(gas, speedUp + 7);
            const auto p = t.b.position();
            const float ashore = t.world.height(p.x, p.z);
            printf("  beach: land is %.2f m above the sea there, %.1f m/s, highest %.2f, tilt %.0f\n", ashore, t.speed(), t.highest, t.tilt);
            ck("runs aground instead of driving onto land" + at, ashore < 1.3f && ashore > -1.2f && t.finite && t.tilt < 45);
            t.go(back, 6);
            ck("and gets off again" + at, t.world.height(t.b.position().x, t.b.position().z) < -1);
        }
        {
            Try t(fps, 0, [](float x, float) { return x > 0 ? -1.f : -4.5f; }, {1, 0, 0});
            t.go(diveOn, 4);
            ck("does not dive into the bed" + at, t.b.position().y > -.7f);
        }
        {
            Try t(fps);
            t.world.slide = [&](glm::vec2 a, glm::vec2 to, float, glm::vec3&) { return glm::vec2(to.x, max(to.y, -20 + .75f)); };
            t.go(gas, 5);
            const float nose = t.b.position().z + t.b.heading().y * .65f;
            ck("does not drive through a wall" + at, nose > -19.35f && t.finite);
        }
        {
            Try t(fps);
            t.go({.stop = true, .open = true}, 1);
            const auto canopy = t.b.part("Canopy");
            const auto top = canopy.joint.position + canopy.joint.rotation * (glm::vec3(0, 1.2f, 0) - canopy.pivot);
            ck("its canopy opens to the right" + at, t.b.opening() == 1 && top.x > 1.2f);
            t.go(halt, 1);
            ck("and closes" + at, t.b.opening() == 0);
        }
    }
    return bad != 0;
}
