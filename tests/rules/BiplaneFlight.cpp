/**
 * @file BiplaneFlight.cpp
 * @brief How the biplane flies: take-off, turns, climbs, rolls, stalls, landings, crashes and water, at several frame rates.
 */

#include "environment/Biplane.h"
#include "environment/Heading.h"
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

/// As in biplane.glb.
Biplane::Frame frame()
{
    return {{0, 1, -1.66f}, {0, 1.4f, 2.46f}, {0, 1.13f, 2.385f}, {{-1.95f, 2.38f, -.63f}, {1.95f, 2.38f, -.63f}, {-1.62f, .77f, -.09f}, {1.62f, .77f, -.09f}},
            {{-.79f, .27f, -.72f}, {.79f, .27f, -.72f}}, {0, .7f, 2.36f}, {0, 1.1f, -.58f}, {0, 1.08f, -.03f}};
}

struct Try
{
    float fps;
    Vehicle::World world;
    Biplane b;
    float fastest = 0, highest = -1e9f, lowest = 1e9f, tilt = 0, jump = 0, steered = 0;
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

    void go(Vehicle::Wish wish, float seconds)
    {
        for (int i = 0; i < int(seconds * fps); ++i)
        {
            const auto last = b.position();
            b.update(wish, world, 1 / fps);
            const auto p = b.position();
            highest = max(highest, above());
            lowest = min(lowest, above());
            fastest = max(fastest, speed());
            tilt = max(tilt, glm::degrees(abs(b.roll())));
            jump = max(jump, glm::distance(last, p) * fps - max(speed(), 1.f) * 1.3f);
            steered += b.steered();
            finite &= isfinite(p.x + p.y + p.z + b.roll() + b.pitch() + speed());
        }
    }
    void fresh() { fastest = tilt = jump = steered = 0, highest = -1e9f, lowest = 1e9f; }
    void fly(float height, float speed)
    {
        b.m_centre.y += height, b.m_velocity = {0, 0, -speed}, b.m_pitch = 0, b.m_throttle = .7f, b.m_isDown = b.m_isResting = false, b.m_sinceGround = 9;
        fresh();
    }
    float speed() { return glm::length(b.velocity()); }
    float above() { const auto p = b.position(); return p.y - world.height(p.x, p.z); }
    float to(glm::vec2 way) { return Heading::angleTo(b.heading(), way); }
};

int main()
{
    const auto flat = [](float, float) { return 0.f; };
    const Vehicle::Wish ahead, gas{.way = {0, 1}}, idle{.way = {0, -1}}, halt{.stop = true};
    const auto look = [](glm::vec2 way, float up = 0, glm::vec2 keys = {0, 0}) { return Vehicle::Wish{.way = keys, .facing = glm::normalize(way), .aim = up}; };

    for (float fps : {30.f, 60.f, 144.f, 400.f})
    {
        const string at = " at " + to_string(int(fps)) + " fps";
        Try t(fps, flat);
        const auto tail = t.b.onBody({0, .515f, 2.46f}), wheel = t.b.onBody({.79f, 0, -.72f});
        printf("  stands with its wheels at %.3f and its tail at %.3f, pitch %.1f\n", wheel.y, tail.y, glm::degrees(t.b.pitch()));
        ck("stands on its wheels and its tail" + at, t.b.isResting() && abs(wheel.y) < .06f && abs(tail.y) < .06f && t.b.canLeave());
        const auto stood = t.b.position();
        t.go(ahead, 2);
        ck("and does not creep" + at, t.b.position() == stood);

        // Taking off with W alone
        float run = 0, time = 0;
        while (!t.b.isInAir() && time < 15) t.go(gas, .1f), time += .1f, run = -t.b.position().z;
        printf("  off the ground after %.1f s and %.0f m, at %.1f m/s\n", time, run, t.speed());
        ck("takes off by itself after a short run" + at, t.b.isInAir() && run < 60 && time < 7);
        t.go(gas, 2);
        const float height = t.above();
        ck("and climbs away" + at, height > 2);
        t.fresh();
        t.go(ahead, 8);
        printf("  from %.1f m: between %.1f and %.1f m, %.1f m/s\n", height, t.lowest, t.highest, t.speed());
        ck("flies level without touching anything" + at, t.highest - t.lowest < 4 && t.speed() > 24 && t.speed() < 31 && abs(t.b.roll()) < .02f && abs(t.b.position().x) < .5f);

        for (float side : {-1.f, 1.f})
        {
            Try c(fps, flat);
            c.fly(60, 22);
            c.b.m_throttle = 1;
            c.go(look({side, 0}), 1);
            ck("leans into the turn" + at, c.b.roll() * side > .5f);
            const float early = c.tilt;
            c.go(look({side, 0}), 4);
            printf("  turned to within %.2f, leaning %.0f degrees, height %.1f to %.1f, %.1f m/s\n", c.to({side, 0}), early, c.lowest, c.highest, c.speed());
            ck("turns to where the pilot looks, and levels out" + at, abs(c.to({side, 0})) < .06f && abs(c.b.roll()) < .1f && c.highest - c.lowest < 6 && c.speed() > 18);

            Try r(fps, flat);
            r.fly(60, 24);
            float round = 0, last = 0;
            for (int i = 0; i < int(2.2f * fps); ++i) r.go(look({0, -1}, 0, {side, 0}), 1.01f / fps), round += remainder(r.b.roll() - last, 6.2832f), last = r.b.roll();
            r.go(ahead, 3);
            printf("  rolled %.0f degrees, then to %.1f, height %.1f to %.1f\n", glm::degrees(round), glm::degrees(r.b.roll()), r.lowest, r.highest);
            ck("a key rolls it all the way round" + at, round * side > 5.5f && abs(r.b.roll()) < .1f && r.lowest > 50 && abs(r.to({0, -1})) < .05f);
        }

        Try u(fps, flat);
        u.fly(60, 26);
        u.b.m_throttle = 1;
        u.go(look({0, -1}, .5f), 4);
        const float climbed = u.above() - 60, slow = u.speed();
        u.go(look({0, -1}, -.6f), 3);
        printf("  climbed %.0f m to %.1f m/s, then dived at %.1f m/s\n", climbed, slow, u.speed());
        ck("climbs, which costs speed" + at, climbed > 20 && slow < 24 && slow > 10);
        ck("and dives, which gains it" + at, u.speed() > slow + 8 && u.b.velocity().y < -5);

        // Straight up without power
        Try s(fps, flat);
        s.fly(120, 20);
        s.b.m_throttle = 0;
        float dropped = 0;
        for (int i = 0; i < 80; ++i) s.go(look({0, -1}, .9f), .1f), dropped = min(dropped, s.b.pitch());
        printf("  stall: nose down to %.0f degrees, height %.0f to %.0f, %.1f m/s\n", glm::degrees(dropped), s.lowest, s.highest, s.speed());
        ck("the nose drops without speed" + at, dropped < -.1f && s.finite && s.jump < 1);
        s.go(look({0, -1}, 0, {0, 1}), 5);
        ck("and it flies again" + at, s.speed() > 18 && s.b.pitch() > -.1f && s.above() > 5);

        // Landing: no throttle, a bit down, and level just above the ground
        Try l(fps, flat);
        l.fly(12, 18);
        l.b.m_throttle = .1f;
        for (int i = 0; i < 300 && l.above() > 1.5f; ++i) l.go(look({0, -1}, -.15f, {0, -1}), .1f);
        const float down = -l.b.velocity().y;
        l.fresh();
        l.go(idle, 1.5f);
        const float hop = l.highest;
        l.go(halt, 6);
        printf("  came down at %.1f m/s, hopped %.2f m, stopped at %.1f m/s\n", down, hop, l.speed());
        ck("lands and stops" + at, l.b.isResting() && hop < 2 && l.b.canLeave() && abs(l.b.roll()) < .05f && l.jump < 2);
        l.go(idle, 3);
        ck("backs up a little" + at, l.b.velocity().z > .8f && l.speed() < 2.5f);

        for (float dive : {-.5f, -1.f})
        {
            Try x(fps, flat);
            x.fly(50, 28);
            x.go(look({0, -1}, dive), 4);
            const float hit = x.fastest;
            x.go(halt, 8);
            printf("  crash at %.1f m/s: bounced, ends at %.2f m, tilt %.2f, pitch %.2f, %.2f m/s\n", hit, x.above(), x.b.roll(), x.b.pitch(), x.speed());
            ck("a crash bounces and leaves it on its wheels" + at, x.finite && x.b.isResting() && abs(x.b.roll()) < .1f && x.b.onBody({0, 1.5f, 0}).y > 1 && x.lowest > -.7f);
        }
        Try v(fps, flat);
        v.fly(4, 20);
        v.b.m_roll = 3.1f;
        v.go(look({0, -1}, -.3f, {.01f, 0}), 1.5f);
        v.go(halt, 8);
        printf("  upside down: ends with roll %.2f at %.2f m\n", v.b.roll(), v.above());
        ck("gets back up after landing upside down" + at, v.b.isResting() && abs(v.b.roll()) < .1f);

        // A hill it cannot climb over
        Try h(fps, [](float, float z) { return z < -80 ? (-z - 80) * 1.2f : 0.f; });
        h.fly(10, 26);
        h.go(gas, 8);
        h.go(halt, 12);
        printf("  hillside: %.2f m above it, %.2f m/s, lowest %.2f\n", h.above(), h.speed(), h.lowest);
        ck("does not fly through a hill" + at, h.finite && h.lowest > -1.6f && h.above() < 2);

        for (float degrees : {15.f, -15.f})
        {
            Try g(fps, [=](float x, float z) { return -z * tan(glm::radians(degrees)) + .15f * sin(x * .5f) * cos(z * .4f); });
            const bool held = g.b.isResting();
            g.go(look({0, -1}, .35f, {0, 1}), 12);
            printf("  %.0f degrees: held %d, %.1f m above it at %.1f m/s\n", degrees, held, g.above(), g.speed());
            ck("stands on a bumpy slope, and takes off from it" + at, held && g.above() > 2 && g.finite);
        }

        // A tree in the way of one wing, and a wall ahead
        Try w(fps, flat);
        w.world.slide = [&](glm::vec2, glm::vec2 to, float, glm::vec3&) { return glm::vec2(to.x, max(to.y, -60.f)); };
        w.fly(8, 24);
        w.go(gas, 5);
        printf("  wall: at %.1f, %.1f m/s\n", w.b.position().z, w.speed());
        ck("does not fly through a wall" + at, w.b.position().z > -61 && w.finite);

        Try taxi(fps, flat);
        taxi.go(gas, .4f);
        auto way = taxi.b.heading();
        for (int i = 0; i < int(3 * fps); ++i)
        {
            taxi.go({.way = {1, 0}, .facing = way}, 1.01f / fps);
            way = Heading::rotated(way, taxi.b.steered());
        }
        printf("  taxi: turned %.2f to the right, at %.1f m/s\n", Heading::angleTo({0, -1}, taxi.b.heading()), taxi.speed());
        ck("D steers to the right on the ground" + at, Heading::angleTo({0, -1}, taxi.b.heading()) > .5f && !taxi.b.isInAir());

        // The sea, with waves
        Try sea(fps, [](float, float z) { return z < 0 ? max(z * .15f, -9.f) : 0.f; });
        sea.world.seaLevel = -1.5f;
        float now = 0;
        sea.world.sea = [&](float x, float) { return Vehicle::Sea{-1.5f + .2f * sin(x * .3f + now), {0, .2f * cos(x * .3f + now), 0}}; };
        sea.b.m_centre.z = -120;
        sea.b.m_centre.y = 0;
        sea.fly(8, 20);
        int splashes = 0;
        for (int i = 0; i < int(10 * fps); ++i)
        {
            now += 1 / fps;
            sea.go(look({0, 1}, -.3f, {0, -1}), 1.01f / fps);
            for (const auto& stir : sea.b.stirs()) splashes += stir.isSplash;
        }
        printf("  on the water: afloat %d, %.2f m above the sea level, %.2f m/s, %d splashes\n", sea.b.isAfloat(), sea.b.position().y + 1.5f, sea.speed(), splashes);
        ck("splashes down and floats" + at, sea.b.isAfloat() && splashes > 0 && splashes < 200 && sea.b.position().y > -2.6f && sea.b.position().y < -1.4f);
        sea.go(halt, 5);
        ck("and one can get out" + at, sea.b.canLeave() && sea.b.isResting());
        sea.fresh();
        const float far = sea.b.position().z;
        sea.go(look({0, 1}, .5f, {0, 1}), 10);
        printf("  paddled %.1f m, up to %.1f m/s\n", sea.b.position().z - far, sea.fastest);
        ck("paddles slowly, and cannot take off" + at, sea.fastest < 3.5f && !sea.b.isInAir() && sea.b.position().z - far > 10);
        sea.go(look({0, 1}, 0, {0, 1}), 60);
        ck("reaches the beach, and can fly from there" + at, sea.b.position().z > 0 && sea.finite);

        // By hand
        const auto hand = [](float roll, float pull, float rudder = 0, float gas = 0) { return Vehicle::Wish{.way = {0, gas}, .byHand = true, .stick = {roll, pull}, .rudder = rudder}; };
        const auto up = [](Try& a) { return (a.b.body().rotation * glm::vec3(0, 1, 0)).y; };
        {
            Try o(fps, flat);
            o.go(hand(0, 0, 0, 1), 9);
            printf("  by hand: %.1f m up after nine seconds of throttle, pitch %.2f\n", o.above(), o.b.pitch());
            ck("takes off with the throttle alone, and climbs gently" + at, o.above() > 5 && o.b.pitch() > .05f && o.b.pitch() < .3f);

            Try n(fps, flat);
            n.fly(60, 25);
            n.b.m_throttle = 1;
            n.go(hand(0, 0), 5);
            ck("flies straight and level with the stick let go" + at, n.highest - n.lowest < 4 && abs(n.b.position().x) < .5f && n.tilt < 1);

            for (float side : {-1.f, 1.f})
            {
                Try e(fps, flat);
                e.fly(60, 25);
                e.b.m_throttle = 1;
                e.go(hand(side, 0), .4f);
                const float leaned = e.b.roll() * side;
                e.go(hand(0, 0), .8f);
                const float kept = e.b.roll() * side, turned = -e.to({0, -1}) * side;
                e.go(hand(0, 0), 7);
                printf("  leaned %.2f, kept %.2f, turned %.2f and %.2f in all, ends at %.2f, height %.1f to %.1f\n", leaned, kept, turned, -e.to({0, -1}) * side, e.b.roll(), e.lowest, e.highest);
                ck("a bank turns it to that side" + at, leaned > .6f && turned > .3f);
                ck("keeps it for a moment, and then comes level" + at, kept > .7f * leaned && abs(e.b.roll()) < .06f && e.lowest > 50);

                Try y(fps, flat);
                y.fly(60, 25);
                y.go(hand(0, 0, side), 1.5f);
                printf("  rudder turned %.2f, leaning %.2f\n", -y.to({0, -1}) * side, y.b.roll());
                ck("the rudder turns it flat" + at, -y.to({0, -1}) * side > .4f && abs(y.b.roll()) < .25f);

                Try r(fps, flat);
                r.fly(60, 25);
                r.b.m_throttle = 1;
                float round = 0, last = 0;
                for (int i = 0; i < int(2.2f * fps); ++i) r.go(hand(side, 0), 1.01f / fps), round += remainder(r.b.roll() - last, 6.2832f), last = r.b.roll();
                printf("  rolled %.0f degrees, height %.1f to %.1f, off by %.2f\n", glm::degrees(round), r.lowest, r.highest, r.to({0, -1}));
                ck("rolls all the way round" + at, round * side > 5.5f && r.lowest > 40 && r.jump < 1);
            }

            Try l(fps, flat);
            l.fly(60, 28);
            l.b.m_throttle = 1;
            float round = 0, slowest = 99, tightest = 1, time = 0;
            auto last = l.b.body().rotation;
            for (; round < 6.2832f && time < 9; time += 1 / fps)
            {
                l.go(hand(0, 1), 1.01f / fps);
                const auto now = l.b.body().rotation;
                const auto nose = glm::inverse(last) * now * glm::vec3(0, 0, -1);
                round += atan2(nose.y, -nose.z), tightest = min(tightest, abs(glm::dot(last, now))), last = now;
                slowest = min(slowest, l.speed());
            }
            printf("  loop: %.1f s, height %.1f to %.1f, slowest %.1f m/s, ends with pitch %.2f roll %.2f, heading off by %.2f\n", time, l.lowest, l.highest, slowest, l.b.pitch(), l.b.roll(), l.to({0, -1}));
            ck("loops with the stick pulled back" + at, round > 6.2f && time < 6 && l.lowest > 40 && slowest > 8 && l.finite);
            ck("smoothly, and comes out the way it went in" + at, tightest > cos(.5f * 2.6f / fps) && abs(l.b.roll()) < .1f && abs(l.to({0, -1})) < .1f && l.jump < 1);

            Try i(fps, flat);
            i.fly(80, 26);
            i.b.m_throttle = 1;
            i.b.m_roll = 3.14f;
            i.go(hand(0, 0), 5);
            printf("  upside down: up %.2f, height %.1f to %.1f\n", up(i), i.lowest, i.highest);
            ck("stays upside down" + at, up(i) < -.95f && i.lowest > 70);
            i.go(ahead, 4);
            ck("until the mouse takes over" + at, up(i) > .95f && i.finite);

            Try d(fps, flat);
            d.fly(200, 26);
            d.b.m_throttle = 1, d.b.m_pitch = 1.5707f, d.b.m_velocity = {0, 26, 0};
            d.go(hand(0, 0), 1);
            ck("flies straight up for a while" + at, d.finite && d.b.pitch() > 1.2f);
            d.b.m_throttle = 0;
            float dropped = 9;
            for (int k = 0; k < 70; ++k) d.go(hand(0, 0), .1f), dropped = min(dropped, d.b.pitch());
            printf("  straight up without power: nose down to %.2f, height %.0f to %.0f, %.1f m/s\n", dropped, d.lowest, d.highest, d.speed());
            ck("and the nose drops without speed" + at, dropped < -.2f && d.finite && d.jump < 1);

            Try m(fps, flat);
            m.fly(695, 28);
            m.b.m_throttle = 1;
            m.world.seaLevel = 0;
            for (int k = 0; k < 60; ++k) m.go(hand(0, k % 3 ? .3f : 0), .1f);
            printf("  ceiling: up to %.0f m\n", m.highest);
            ck("does not leave the sky" + at, m.highest < 735);

            // Wild flying, down to the ground
            Try w(fps, flat);
            w.fly(40, 26);
            for (int k = 0; k < 60; ++k) w.go(hand(sin(k * 1.7f), cos(k * .9f), sin(k * .5f), 1), .3f);
            w.go(halt, 10);
            printf("  wild: ends at %.2f m, roll %.2f, %.2f m/s, lowest %.2f\n", w.above(), w.b.roll(), w.speed(), w.lowest);
            ck("survives a clumsy pilot" + at, w.finite && w.lowest > -1.6f && abs(w.b.roll()) < .1f);

            Try g(fps, flat);
            g.go(hand(0, 0, 0, 1), .5f);
            g.go(hand(1, 0), 2);
            const float stick = -g.to({0, -1});
            g.go(hand(0, 0, 1), 1);
            ck("the stick and the rudder steer it on the ground" + at, stick > .3f && -g.to({0, -1}) > stick + .1f && !g.b.isInAir());
        }

        const auto parts = t.b.part("Propeller");
        ck("its parts stay in their places" + at, glm::distance(parts.joint.position, t.b.onBody(parts.pivot)) < .001f);
    }
    return bad != 0;
}
