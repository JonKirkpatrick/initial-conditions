/**
 * @file CharacterMoves.cpp
 * @brief Hopping, jumping, rolling and swimming as a character, at several frame rates.
 */

#include "environment/CharacterControl.cpp"
#include "environment/CollisionWorld.cpp"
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

const glm::vec2 EAST(1, 0), WEST(-1, 0);

/// A character on a slope that rises to the east, or at sea.
struct Try
{
    OrbPhysics o;
    CollisionWorld props;
    CharacterControl c;
    float slope, fps, seaDepth;
    glm::vec3 normal;
    float highest = -1e9f, fastest = 0; // Of the bottom above the ground, in metres. Metres per second
    int hops = 0;

    Try(float fps, float slopeDegrees = 0, float seaDepth = 0)
        : slope(tan(glm::radians(slopeDegrees))), fps(fps), seaDepth(seaDepth),
          normal(glm::normalize(glm::vec3(-slope, 1, 0)))
    {
        OrbBody b;
        b.radius = b.groundRadius = 0.43f;
        b.inverseMass = 1 / (0.43f * 0.43f * 3);
        b.position = {10000, 0.44 + seaDepth, 9000};
        o.add(b);
        c.reset({0, -1});
        run(1, {});
    }

    OrbBody& b() { return o.bodies()[0]; }

    double x() { return b().position.x - 10000; }

    float speed() { return glm::length(glm::vec2(b().velocity.x, b().velocity.z)); }

    float up() { return (b().orientation * glm::vec3(0, 1, 0)).y; }

    void run(float seconds, CharacterControl::Wish w)
    {
        const float dt = 1 / fps;
        OrbPhysics::Water water{.at = [&](float, float)
                                { return OrbPhysics::Water::Surface{seaDepth, {0, 1, 0}, {0, 0, 0}}; },
                                .highest = seaDepth};
        const auto ground = [&](float x, float)
        {
            return OrbPhysics::Ground{(x - 10000) * slope, normal};
        };
        highest = -1e9f;
        fastest = 0;
        hops = 0;
        for (int i = 0; i < lround(seconds * fps); i++)
        {
            c.update(o, 0, w, normal, water.at(0, 0), dt);
            hops += c.hasHopped();
            o.update(dt, ground, props, {{0, -10000, 0}, .65f, 1.95f}, seaDepth > 0 ? &water : nullptr);
            highest = max(highest, float(b().position.y - x() * slope) - 0.43f);
            fastest = max(fastest, speed());
        }
    }
};

int main()
{
    float hopping[3], tapped[3], held[3], rolling[3];
    int n = 0;
    for (float fps : {30.f, 60.f, 144.f})
    {
        const string at = " at " + to_string(int(fps)) + " fps";
        {
            Try t(fps);
            t.run(1, {});
            ck("stands still by itself" + at, t.speed() < .02f && t.up() > .999f && abs(t.x()) < .05);
            const double from = t.x();
            t.run(3, {EAST});
            hopping[n] = (t.x() - from) / 3;
            printf("  hops at %.2f m/s, %d hops, %.2f m high\n", hopping[n], t.hops, t.highest);
            ck("hops about as fast as set" + at, hopping[n] > 4.5f && hopping[n] < 5.8f);
            ck("in small hops" + at, t.hops >= 5 && t.hops <= 8 && t.highest > .15f && t.highest < .45f);
            ck("facing where it goes" + at, glm::dot(Heading::of(t.b().orientation), EAST) > .99f && t.up() > .98f);
            const double stop = t.x();
            t.run(1, {});
            printf("  stops within %.2f m\n", t.x() - stop);
            ck("stops soon" + at, t.speed() < .1f && t.x() - stop < 2.2);
            t.run(1, {EAST});
            const double turn = t.x();
            t.run(1, {WEST});
            ck("turns back within a second" + at, t.b().velocity.x < -3.5f && turn - t.x() > 1.5);
        }
        {
            Try t(fps);
            t.run(.07f, {{}, true});
            float high = t.highest;
            t.run(1, {});
            tapped[n] = max(high, t.highest);
            t.run(1.2f, {{}, true});
            held[n] = t.highest;
            printf("  jumps %.2f m high if tapped, %.2f m if held, %d kicks\n", tapped[n], held[n], t.hops);
            ck("a held jump goes much higher than a tap" + at,
               held[n] > 1.6f && held[n] < 2.3f && tapped[n] < .6f * held[n]);
            t.run(1, {{}, true});
            ck("holding the key does not jump again" + at, t.hops == 0);
            bool always = true;
            for (float wait = .5f; wait < 1.1f; wait += .07f) // Anywhere in a hop
            {
                Try u(fps);
                u.run(wait, {EAST});
                u.run(1, {EAST, true});
                always &= u.highest > 1.6f && u.highest < 2.5f;
            }
            ck("jumps at any moment while hopping, but not much higher" + at, always);
        }
        {
            Try t(fps);
            t.run(4, {EAST, false, true});
            rolling[n] = t.speed();
            printf("  rolls at %.2f m/s, spins at %.1f rad/s\n", t.speed(), glm::length(t.b().spin));
            ck("rolls faster than it hops, on the ground" + at, rolling[n] > 9 && rolling[n] < 12 && t.highest < .1f);
            ck("without slipping" + at, abs(glm::length(t.b().spin) * .43f / t.speed() - 1) < .15f);
            t.run(.2f, {EAST, true, true});
            ck("jumps out of a roll and keeps its speed" + at, t.highest > .6f && t.speed() > 9);
            t.run(2, {});
            ck("gets up again after rolling" + at, t.up() > .99f && t.speed() < .1f);
        }
        {
            Try up(fps, 25), down(fps, 25), rolls(fps, 12), rests(fps, 25);
            up.run(3, {EAST});
            down.run(3, {WEST});
            rolls.run(5, {{}, false, true});
            rests.run(3, {});
            printf("  25 degrees: %.1f m up, %.1f m down in 3 s; rolls down 12 degrees at %.1f m/s\n", up.x(),
                   -down.x(), rolls.speed());
            ck("climbs a hill, slower than it comes down" + at, up.x() > 6 && -down.x() > up.x());
            ck("rolls downhill by itself" + at, rolls.speed() > 5);
            ck("does not slide off a hill" + at, abs(rests.x()) < .3);
            Try fast(fps, 12);
            fast.run(6, {WEST, false, true});
            ck("faster downhill than on the flat" + at, fast.speed() > 14);
            Try cliff(fps, 65);
            cliff.run(3, {EAST});
            ck("does not climb a cliff" + at, cliff.x() < 1.5);
        }
        {
            Try t(fps, 0, 3);
            t.run(3, {});
            const float rest = t.b().position.y;
            ck("floats upright" + at, rest > 2.8f && rest < 3.5f && t.up() > .98f && t.c.isSwimming());
            const double from = t.x();
            t.run(4, {EAST});
            printf("  swims at %.2f m/s\n", (t.x() - from) / 4);
            ck("swims, slower than it hops" + at, (t.x() - from) / 4 > 1.5 && (t.x() - from) / 4 < 3.5);
            t.run(1, {{}, true});
            printf("  jumps %.2f m out of the water\n", t.highest + .43f - rest);
            ck("jumps out of the water" + at, t.highest + .43f - rest > .4f);
        }
        {
            // Running, crouching and diving
            Try t(fps);
            const auto pace = [&](CharacterControl::Wish w) { t.run(1, w); const double from = t.x(); t.run(2, w); return float(t.x() - from) / 2; };
            const float usual = pace({.way = EAST}), quick = pace({.way = EAST, .run = true}), low = pace({.way = EAST, .crouch = true}), half = pace({.way = EAST * .5f});
            printf("  goes at %.2f m/s, runs at %.2f, crouches at %.2f, half pushed %.2f\n", usual, quick, low, half);
            ck("runs faster" + at, quick > 1.25f * usual && quick < 1.6f * usual);
            ck("crouches along slowly" + at, low > .2f * usual && low < .6f * usual && t.up() > .99f);
            ck("a gentle push goes slower" + at, half > .3f * usual && half < .7f * usual);
        }
        {
            Try t(fps, 0, 8);
            t.run(3, {});
            const auto depth = [&] { return 8 - float(t.b().position.y); };
            const float afloat = depth();
            t.run(1.5f, {.crouch = true});
            const float down = depth();
            t.run(3, {});
            const float stays = depth();
            const double from = t.x();
            t.run(3, {.way = EAST});
            const float swims = float(t.x() - from) / 3, level = depth();
            t.run(1, {.way = EAST, .run = true});
            const float quick = t.speed();
            t.run(8, {.crouch = true});
            const float bottom = depth();
            const bool stillDives = t.c.isDiving();
            t.run(1, {.jump = true});
            const float rises = bottom - depth();
            t.run(8, {.jump = true});
            t.run(2, {});
            printf("  dives %.2f m in 1.5 s, stays at %.2f, swims at %.2f and %.2f m/s, bottom at %.2f, rises %.2f m in a second, ends at %.2f\n", down, stays, swims, quick, bottom, rises, depth());
            ck("dives" + at, down > 1.5f && down < 4);
            ck("and stays down there by itself" + at, abs(stays - down) < .4f && abs(level - stays) < .3f);
            ck("swims below the surface, and faster if it hurries" + at, swims > 1.5f && swims < 3 && quick > 1.3f * swims);
            ck("reaches the bottom and is still a diver" + at, abs(bottom - 7.57f) < .1f && stillDives);
            ck("comes up again and floats" + at, rises > 1.2f && abs(depth() - afloat) < .15f && !t.c.isDiving() && t.c.isSwimming());
            Try wades(fps);
            wades.run(1, {.crouch = true});
            ck("on land nobody dives" + at, !wades.c.isDiving() && wades.c.isCrouching() && abs(wades.highest) < .05f);
        }
        n++;
    }
    const auto same = [](const float* v, float within)
    {
        return abs(v[0] - v[2]) < within * v[1] && abs(v[1] - v[2]) < within * v[1];
    };
    ck("hops as fast at any frame rate", same(hopping, .08f));
    ck("jumps as high at any frame rate", same(held, .08f));
    ck("rolls as fast at any frame rate", same(rolling, .05f));
    return bad ? 1 : 0;
}
