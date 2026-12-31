/**
 * @file FireflyRules.cpp
 * @brief Fireflies come out at dusk, live where it suits them, stay off the ground, and blink one by one.
 */

#include "environment/Fireflies.h"
#include <cmath>
#include <cstdio>
int bad = 0;

void ck(const char* n, bool b)
{
    printf("%s  %s\n", b ? "PASS" : "FAIL", n);
    bad += !b;
}

int main(int, char** a)
{
    const FirefliesKind kind = loadFirefliesKind(std::string(a[1]) + "/fireflies.json");
    const auto place = [&](Cover cover) { return kind.places[size_t(cover)]; };
    ck("the file has some", kind.most > 50 && kind.brightness > 0 && kind.size > 0);
    ck("they like marshes, and not rock, sand or ice", place(Cover::Marsh) > .5f && place(Cover::Marsh) >= place(Cover::Town) && place(Cover::Rock) == 0 && place(Cover::Sand) == 0 && place(Cover::Ice) == 0);

    ck("none by day", Fireflies::share(kind, 1, 0) == 0 && Fireflies::share(kind, .5f, 0) == 0);
    ck("all by night", Fireflies::share(kind, 0, 0) == 1);
    const float dusk = Fireflies::share(kind, .2f, 0);
    ck("some at dusk", dusk > .1f && dusk < .9f);
    ck("none in a gale", Fireflies::share(kind, 0, 20) == 0 && Fireflies::share(kind, 0, .5f * (kind.wind.x + kind.wind.y)) < .9f);

    // West of 0 suits them, east does not
    const auto height = [](float x, float z) { return 10 + 3 * std::sin(x * .1f) + z * .05f; };
    const Fireflies::Ground half{height, [](float x, float) { return std::optional(x < 0 ? 1.f : 0.f); }};
    const Fireflies::Ground all{height, [](float, float) { return std::optional(1.f); }};
    const Fireflies::Ground some{height, [](float, float) { return std::optional(.3f); }};

    Fireflies swarm(kind);
    glm::vec2 me(0, 0);
    bool above = true, inRange = true, west = true, finite = true;
    int least = 1 << 30, most = 0;
    for (int i = 0; i < 60 * 60; ++i) {
        swarm.update(1 / 60.f, me, 0, 1, half);
        std::vector<Glow> now;
        swarm.glow(now);
        if (i > 0) least = std::min(least, (int)now.size()), most = std::max(most, (int)now.size());
        for (const Glow& g : now) {
            finite = finite && std::isfinite(g.place.x + g.place.y + g.place.z + g.colour.g);
            const float up = g.place.y - height(g.place.x, g.place.z);
            above = above && up > .1f && up < kind.height.y + 1;
            inRange = inRange && glm::distance(glm::vec2(g.place.x, g.place.z), me) <= kind.range + .01f;
            west = west && g.place.x < kind.drifts * 1.1f;
        }
    }
    printf("  %d live there, %d to %d shine at a time\n", swarm.living(), least, most);
    ck("half of them find a place where half of the land suits them", std::abs(swarm.living() - kind.most / 2) < kind.most / 8);
    ck("only there", west);
    ck("off the ground, but near it", above && finite);
    ck("around the player", inRange);
    ck("they blink one by one", least > 0 && most < swarm.living() * 3 / 4);

    // One alone, so that it cannot be taken for another
    FirefliesKind alone = kind;
    alone.most = 1;
    Fireflies one(alone);
    float jump = 0, last = 0, brightest = 0;
    for (int i = 0; i < 60 * 60; ++i) {
        one.update(1 / 60.f, {0, 0}, 0, 1, all);
        std::vector<Glow> now;
        one.glow(now);
        const float light = now.empty() ? 0 : now[0].colour.g / kind.brightness;
        jump = std::max(jump, std::abs(light - last)), brightest = std::max(brightest, light);
        last = light;
    }
    printf("  one gets up to %.2f bright, and changes by at most %.2f in a frame\n", brightest, jump);
    ck("and without a jump", brightest > .05f && jump < .25f * brightest);

    // As dense wherever one goes
    Fireflies walker(kind);
    float fewest = 1e9f, densest = 0;
    for (int i = 0; i < 3000; ++i) {
        me += glm::vec2(.4f, -.1f);
        walker.update(1 / 60.f, me, 0, 1, some);
        fewest = std::min(fewest, (float)walker.living()), densest = std::max(densest, (float)walker.living());
    }
    printf("  on the way %.0f to %.0f live around the player\n", fewest, densest);
    ck("as many wherever one goes", fewest > .2f * kind.most && densest < .4f * kind.most);
    walker.update(1 / 60.f, me + glm::vec2(5000, -7000), 0, 1, all);
    ck("also after a long jump", walker.living() == kind.most);

    Fireflies early(kind);
    int shine = 0;
    for (int i = 0; i < 600; ++i) early.update(1 / 60.f, {0, 0}, .2f, 1, all), shine += early.shining();
    Fireflies late(kind);
    int night = 0;
    for (int i = 0; i < 600; ++i) late.update(1 / 60.f, {0, 0}, 0, 1, all), night += late.shining();
    ck("fewer at dusk than at night", shine > 0 && shine < night * 9 / 10);
    late.update(1 / 60.f, {0, 0}, 1, 1, all);
    ck("gone in the morning", late.shining() == 0);

    bool known = false;
    Fireflies waiting(kind);
    const Fireflies::Ground loading{height, [&](float, float) { return known ? std::optional(1.f) : std::nullopt; }};
    waiting.update(1 / 60.f, {0, 0}, 0, 1, loading);
    const int before = waiting.living();
    known = true;
    waiting.update(1 / 60.f, {0, 0}, 0, 1, loading);
    ck("they wait until the land has loaded", before == 0 && waiting.living() == kind.most);
    return bad != 0;
}
