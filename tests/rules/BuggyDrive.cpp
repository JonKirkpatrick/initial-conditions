/**
 * @file BuggyDrive.cpp
 * @brief How the buggy drives: speed, bends, slides, slopes, jumps, walls and water, at several frame rates.
 */

#include "environment/Buggy.h"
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

/// As in buggy.glb.
Buggy::Frame frame()
{
    Buggy::Frame f{};
    for (int side = 0; side < 2; ++side)
    {
        const float s = side == 0 ? -1.0f : 1.0f;
        f.arms[side] = {s * .17f, .37f, -.8f}, f.arms[2 + side] = {s * .42f, .37f, .26f};
        f.wheels[side] = {s * .71f, .31f, -.8f}, f.wheels[2 + side] = {s * .735f, .39f, .78f};
        f.shocks[side] = {s * .23f, .7f, -.8f}, f.shocks[2 + side] = {s * .4f, .86f, .655f};
        f.rods[side] = {s * .47f, .36f, -.8f}, f.rods[2 + side] = {s * .49f, .45f, .7f};
        f.knuckles[side] = {s * .56f, .31f, -.8f};
    }
    f.steeringWheel = {0, .865f, -.545f}, f.column = {0, .985f, -.385f}, f.seat = {0, .44f, 0};
    return f;
}

struct Try
{
    float fps;
    Vehicle::World world;
    Buggy b;
    float tilt = 0, slip = 0, highest = -1e9f, fastest = 0, air = 0;
    bool finite = true;

    static Vehicle::World land(function<float(float, float)> h)
    {
        Vehicle::World world;
        world.height = h;
        world.normal = [h](float x, float z)
        {
            const float e = .05f;
            return glm::normalize(glm::vec3(h(x - e, z) - h(x + e, z), 2 * e, h(x, z - e) - h(x, z + e)));
        };
        return world;
    }
    Try(float fps, function<float(float, float)> h) : fps(fps), world(land(h)), b(frame(), {0, 0, 0}, {0, -1}, world) {}

    void go(const Vehicle::Wish& wish, float seconds)
    {
        for (int i = 0; i < int(seconds * fps); ++i)
        {
            b.update(wish, world, 1 / fps);
            const auto up = b.body().rotation * glm::vec3(0, 1, 0);
            const auto p = b.position();
            tilt = max(tilt, glm::degrees(acos(min(up.y, 1.f))));
            slip = max(slip, glm::degrees(abs(b.slip())));
            highest = max(highest, p.y - world.height(p.x, p.z));
            fastest = max(fastest, glm::length(b.velocity()));
            air += b.isInAir() / fps;
            finite &= isfinite(p.x + p.y + p.z + up.x);
        }
    }
    void fresh() { tilt = slip = fastest = air = 0, highest = -1e9f; }
    float speed() { return glm::length(b.velocity()); }
    float upright() { return (b.body().rotation * glm::vec3(0, 1, 0)).y; }
};

int main()
{
    const auto flat = [](float, float) { return 0.f; };
    const Vehicle::Wish coast, gas{.way = {0, 1}}, back{.way = {0, -1}}, halt{.stop = true};

    for (float fps : {30.f, 60.f, 144.f, 400.f})
    {
        const string at = " at " + to_string(int(fps)) + " fps";
        Try t(fps, flat);
        printf("  stands at %.3f m\n", t.b.position().y);
        ck("stands still on its wheels" + at, t.b.isResting() && abs(t.b.position().y) < .02f && t.upright() > .9999f);
        const auto stood = t.b.position();
        t.go(coast, 2);
        ck("and does not creep" + at, t.b.position() == stood);

        t.go(gas, 2);
        const float after2 = t.speed();
        t.go(gas, 8);
        printf("  %.1f m/s after 2 s, %.1f after 10 s, tilt %.1f\n", after2, t.speed(), t.tilt);
        ck("speeds up to its top speed, straight ahead" + at, after2 > 9 && after2 < 15 && t.speed() > 15 && t.speed() < 20 && t.tilt < 5 && abs(t.b.position().x) < .5f);
        const auto from = t.b.position();
        const float before = t.speed();
        t.go(halt, 4);
        printf("  stops from %.1f m/s in %.1f m\n", before, glm::distance(from, t.b.position()));
        ck("brakes to a halt" + at, t.b.isResting() && glm::distance(from, t.b.position()) < 32);
        t.go(back, 3);
        ck("reverses" + at, t.b.velocity().z > 3.5f && t.speed() < 7);

        for (float side : {-1.f, 1.f})
        {
            Try c(fps, flat);
            c.go(gas, 1);
            c.fresh();
            c.go({.way = {side, 1}}, 5);
            const float turned = c.b.heading().x;
            printf("  full lock: %.1f m/s, tilt %.1f, slip %.0f degrees, still %.1f m from the start\n", c.speed(), c.tilt, c.slip, glm::length(c.b.position()));
            ck("takes bends without falling over" + at, c.tilt < 25 && c.speed() > 5 && c.slip < 45 && c.finite);
            Try d(fps, flat);
            d.go(gas, 1.5f);
            d.go({.way = {side * .5f, 1}}, .5f);
            ck("turns the way it is steered" + at, d.b.heading().x * side > .1f);
            d.go(gas, 1.5f);
            ck("and straightens out" + at, abs(d.b.slip()) < .05f && abs(d.b.m_spin.y) < .1f);
        }

        Try s(fps, flat);
        s.go(gas, 2.2f);
        s.fresh();
        const auto way = s.b.heading();
        s.go({.way = {1, 0}, .jump = true}, 1.2f);
        const float swung = glm::degrees(acos(glm::clamp(glm::dot(way, s.b.heading()), -1.f, 1.f)));
        printf("  handbrake: swung round %.0f degrees, tilt %.1f\n", swung, s.tilt);
        ck("the handbrake swings the back round" + at, swung > 45 && s.tilt < 25);
        s.go(gas, 2);
        ck("and it drives on" + at, abs(s.b.slip()) < .1f && s.speed() > 6);

        for (float degrees : {20.f, 32.f, -30.f})
        {
            Try h(fps, [=](float, float z) { return -z * tan(glm::radians(degrees)); });
            const bool held = h.b.isResting();
            h.go(gas, 4);
            printf("  %.0f degrees: %.1f m/s, away from the slope %.2f m\n", degrees, h.speed(), h.highest);
            ck("holds on a slope, and drives up and down it" + at, held && h.speed() > (degrees > 30 ? 3 : 8) && h.b.velocity().z < 0 && h.highest < .4f);
            h.go(halt, 8);
            printf("  stopped to %.3f m/s\n", h.speed());
            ck("and stops there" + at, h.speed() < .1f);
        }

        Try j(fps, [](float, float z) { return z < -25 && z > -31 ? (-z - 25) * .4f : 0.f; });
        j.go(gas, 3.2f);
        j.go(coast, 2.5f);
        printf("  ramp: %.1f s in the air, %.1f m high, upright %.2f\n", j.air, j.highest, j.upright());
        ck("jumps off a ramp and lands on its wheels" + at, j.air > .5f && j.highest > 1 && j.upright() > .95f && !j.b.isInAir());

        Try u(fps, [](float x, float z) { return .35f * sin(x * .9f) * cos(z * .7f) + 1.5f * sin(z * .12f); });
        for (int i = 0; i < 10; ++i) u.go({.way = {sin(i * 1.3f), 1}, .jump = i % 5 == 4}, 1);
        printf("  bumps: tilt %.0f, %.1f s in the air, up to %.1f m/s\n", u.tilt, u.air, u.fastest);
        ck("copes with bumpy ground" + at, u.finite && u.upright() > .6f && u.fastest < 24 && u.highest < 4);

        for (float roll : {90.f, 180.f})
        {
            Try o(fps, flat);
            o.b.m_turned = glm::angleAxis(glm::radians(roll), glm::vec3(0, 0, 1));
            o.b.m_centre.y = 1.2;
            o.b.m_isResting = false;
            o.go(coast, 4);
            printf("  fell over to %.0f degrees: upright %.2f, at %.2f m, spin %.2f\n", roll, o.upright(), o.b.position().y, glm::length(o.b.m_spin));
            ck("gets back on its wheels" + at, o.upright() > .98f && o.b.position().y < .1f);
        }

        // A wall ahead, taken straight and at an angle
        for (float lean : {0.f, .6f})
        {
            Try w(fps, flat);
            w.world.slide = [&](glm::vec2 a, glm::vec2 to, float, glm::vec3&) { return glm::vec2(to.x, max(to.y, -20 + .8f)); };
            w.go({.way = {lean, 1}}, .5f);
            w.go(gas, 4);
            const auto nose = w.b.position() + w.b.body().rotation * glm::vec3(0, 0, -.5f);
            printf("  wall: middle at %.2f, nose at %.2f, heading %.2f %.2f, %.1f m/s\n", w.b.position().z, nose.z, w.b.heading().x, w.b.heading().y, w.speed());
            ck("does not drive through a wall" + at, nose.z > -19.4f && w.finite && w.upright() > .9f && (lean == 0 || w.speed() > 5));
        }

        Try sea(fps, [](float, float z) { return z * .12f; });
        sea.world.seaLevel = -1;
        sea.go(gas, 8);
        const float deep = -1 - sea.b.position().y;
        sea.go(back, 6);
        printf("  drove in to %.2f m, back out to %.2f\n", deep, -1 - sea.b.position().y);
        ck("drives into shallow water only, and back out" + at, deep > .3f && deep < 1.3f && -1 - sea.b.position().y < deep - .4f);

        const auto& p = t.b;
        bool joined = true;
        for (const char* corner : {"FL", "FR"})
        {
            const auto arm = p.part(string("Arm") + corner), knuckle = p.part(string("Steer") + corner);
            joined &= abs(glm::distance(arm.joint.position, knuckle.joint.position) - glm::distance(arm.pivot, knuckle.pivot)) < .005f;
        }
        ck("its parts stay together" + at, joined);
    }
    return bad != 0;
}
