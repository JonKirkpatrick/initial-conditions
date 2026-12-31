/**
 * @file CampfireRules.cpp
 * @brief A campfire flickers without jumping, its flames and embers stay with it, and the wind leans them.
 */

#include "environment/Campfire.h"
#include <cmath>
#include <cstdio>
#include <fstream>
int bad = 0;

void ck(const char* n, bool b)
{
    printf("%s  %s\n", b ? "PASS" : "FAIL", n);
    bad += !b;
}

int main(int, char** a)
{
    const CampfireKind kind = loadCampfireKind(std::string(a[1]) + "/campfire.json");
    const glm::vec3 ground(11874, 5, 8298);
    const Campfire fire(ground, 1, 1), other(ground, 1, 2), big(ground, 2, 1);

    ck("the file has a fire that burns", kind.flames.count > 5 && kind.embers.count > 3 && kind.light.brightness > 0 && kind.light.reach > 5);
    ck("its light is warm", kind.light.colour.r > kind.light.colour.g && kind.light.colour.g > kind.light.colour.b);

    // Also after hours of play
    float least = 9, most = 0, jump = 0, apart = 0;
    for (double start : {0.0, 36000.0}) {
        float last = fire.flicker(kind, start);
        for (int i = 1; i < 60 * 120; ++i) {
            const double t = start + i / 60.0;
            const float f = fire.flicker(kind, t);
            least = std::min(least, f), most = std::max(most, f), jump = std::max(jump, std::abs(f - last));
            apart = std::max(apart, std::abs(f - other.flicker(kind, t)));
            last = f;
        }
    }
    printf("  flickers from %.2f to %.2f, at most %.3f in a frame\n", least, most, jump);
    ck("it flickers", most - least > .1f && least > .4f && most < 1.6f);
    ck("without jumping", jump < .05f);
    ck("two fires do not flicker in step", apart > .1f);
    ck("the light is above the ground", fire.light(kind, 3).place.y > ground.y + .2f && fire.light(kind, 3).place.y < ground.y + 2);
    ck("a bigger one reaches further", big.light(kind, 3).reach > 1.9f * fire.light(kind, 3).reach);

    bool finite = true, near = true, colours = true, constant = true;
    float highest = 0;
    size_t count = 0;
    glm::vec3 calm(0), windy(0), gale(0), storm(0);
    int flames = 0;
    for (int i = 0; i < 2000; ++i) {
        const double t = 36000 + i * .037;
        std::vector<Glow> g, w, s, h;
        fire.glow(kind, t, {0, 0}, g);
        fire.glow(kind, t, {4, 0}, w);
        fire.glow(kind, t, {8, 0}, s);
        fire.glow(kind, t, {30, 0}, h);
        if (!count) count = g.size();
        constant = constant && g.size() == count;
        for (size_t k = 0; k < g.size(); ++k) {
            const Glow& x = g[k];
            finite = finite && std::isfinite(x.place.x + x.place.y + x.place.z + x.size + x.along.x + x.along.y + x.along.z) && x.size >= 0;
            const glm::vec3 off = x.place - ground;
            near = near && std::hypot(off.x, off.z) < 2.5f && off.y > 0 && off.y < 6;
            colours = colours && x.colour.r >= x.colour.b && x.colour.b >= 0;
            if (x.burnt < 0) continue;
            highest = std::max(highest, off.y + std::abs(x.along.y));
            calm += off, windy += w[k].place - ground, gale += s[k].place - ground, storm += h[k].place - ground, ++flames;
        }
    }
    printf("  %zu glowing things, flames up to %.2f m\n", count, highest);
    ck("everything about it is finite", finite);
    ck("flames and embers stay with the fire", near);
    ck("and are red to yellow", colours);
    ck("as many as the file says", constant && flames == 2000 * kind.flames.count && count >= size_t(kind.flames.count + kind.embers.count));
    ck("flames are as high as they should be", highest > .6f * kind.flames.height && highest < 2 * kind.flames.height);
    ck("they stand straight in calm air", std::abs(calm.x / flames) < .03f && std::abs(calm.z / flames) < .03f);
    ck("and lean with the wind", windy.x / flames > calm.x / flames + .03f);
    ck("but a gale does not blow them away", std::abs(storm.x - gale.x) / flames < .01f);

    std::ofstream("CampfireRules.json") << R"({ "light": { "reach": -4, "core": 3 }, "flames": 7, "smoke": 1 })";
    const CampfireKind odd = loadCampfireKind("CampfireRules.json"), none = loadCampfireKind("nowhere.json"), usual;
    ck("what is wrong in the file is left out", odd.light.reach == usual.light.reach && odd.light.core == 3 && odd.flames.count == usual.flames.count);
    ck("and it does without the file", none.flames.count == usual.flames.count);
    return bad != 0;
}
