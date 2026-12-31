/**
 * @file RibbonShape.cpp
 * @brief Roads as ribbons: where one stands on them, their edges, railings and legs, and how they meet.
 */

#include "environment/RoadRibbon.h"
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>
using namespace std;
using glm::vec2, glm::vec3;

int bad = 0;

void ck(const char* name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    bad += !ok;
}

RibbonLine line(vec3 from, vec3 to, float half, int pieces = 30)
{
    RibbonLine l;
    for (int i = 0; i <= pieces; i++) l.points.push_back({ glm::mix(from, to, float(i) / pieces), half });
    return l;
}

/// A road that leaves a place in a direction, on a plane that rises so much to the east and to the south there
RibbonLine arm(vec3 from, float degrees, float length, float half, vec2 tilt, float bend = 0)
{
    RibbonLine l;
    vec2 at(from.x, from.z);
    float angle = glm::radians(degrees), height = from.y;
    for (float along = 0; along <= length; along += 8)
    {
        const vec2 way(cos(angle), sin(angle));
        const float fades = 1 - glm::smoothstep(0.f, 40.f, along);
        l.points.push_back({ { at.x, height, at.y }, half, dot(tilt, vec2(-way.y, way.x)) * fades });
        height += dot(tilt, way) * fades * 8, at += way * 8.f, angle += bend * 8;
    }
    return l;
}

/// How far the slope jumps between places 5 cm apart, and whether there are holes, around a junction
struct Smoothness {
    float slope = 0, step = 0, wrong = 0;
    int   places = 0, holes = 0;
};
Smoothness smoothness(const RoadRibbons& r, vec2 middle, float around)
{
    Smoothness s;
    constexpr float STEP = .05f;
    for (float x = -around; x < around; x += .83f)
        for (float z = -around; z < around; z += .83f)
        {
            const vec2 at = middle + vec2(x, z);
            if (r.toEdge(at, 8) > -.05f) continue;
            const auto here = r.topAt(at, 1000);
            s.places++;
            if (!here) { s.holes++; printf("      hole at %.2f %.2f, %.3f from the edge\n", at.x, at.y, r.toEdge(at, 8)); continue; }
            if (r.toEdge(at, 8) > -1.4f) continue; // The round edge has a slope of its own
            for (const vec2 way : { vec2(1, 0), vec2(0, 1) })
            {
                const auto next = r.topAt(at + way * STEP, 1000);
                if (!next) { s.holes++; printf("      hole at %.2f %.2f, %.3f from the edge\n", at.x + way.x * STEP, at.y + way.y * STEP, r.toEdge(at, 8)); continue; }
                const float rise = -dot(here->normal, vec3(way.x, 0, way.y)) / here->normal.y;
                s.slope = max(s.slope, distance(here->normal, next->normal));
                s.step  = max(s.step, abs(next->height - here->height));
                s.wrong = max(s.wrong, abs((next->height - here->height) / STEP - rise));
            }
        }
    return s;
}

int main()
{
    constexpr float UP = RoadRibbons::ABOVE;
    {
        // A climb of one in five, 10 m wide
        const RoadRibbons r({ line({ 0, 10, 0 }, { 200, 50, 0 }, 5) });
        float worst = 0, tilt = 0;
        for (float x = 1; x < 199; x += .37f)
            for (float z = -3.7f; z <= 3.7f; z += .5f)
            {
                const auto top = r.topAt({ x, z }, 1000);
                if (!top) { worst = 99; continue; }
                worst = max(worst, abs(top->height - (10 + UP + x / 5))), tilt = max(tilt, abs(top->normal.x / top->normal.y + .2f));
            }
        ck("no steps on a climb", worst < .01f);
        ck("it leans the way it climbs", tilt < .01f);
        ck("none beside it", !r.topAt({ 100, 5.1f }, 1000) && !r.topAt({ 100, -40 }, 1000));
        ck("none for something below it", !r.topAt({ 100, 0 }, 25));
        ck("how far its edge is", abs(r.toEdge({ 100, 9 }, 8) - 4) < .01f && abs(r.toEdge({ 100, 0 }, 8) + 5) < .01f && r.toEdge({ 100, 90 }, 8) == 8);
    }
    {
        // The edge, from the flat top to where it meets the ground
        const RoadRibbons r({ line({ 0, 10, 0 }, { 200, 10, 0 }, 5) });
        float last = 10 + UP, step = 0;
        bool sinks = true;
        for (float z = 0; z < 4.98f; z += .02f)
        {
            const float h = r.topAt({ 100, z }, 1000)->height;
            sinks &= h <= last + 1e-4f;
            if (h > 10) step = max(step, last - h);
            last = h;
        }
        ck("its edge is round, without a step above the ground", sinks && step < .04f);
        ck("and goes into the ground", last < 9.7f);
        const auto part = r.build({ 0, 0 }, [](float, float) { return 10.f; });
        int rails = 0;
        for (const auto& v : part.mesh.vertices) rails += v.material == RoadRibbons::Rail;
        ck("on flat ground there is nothing to run into", part.solids.empty() && !rails && !part.mesh.indices.empty());
    }
    {
        // A valley 60 m wide and 9 m deep, with another road along the bottom
        const auto ground = [](float x, float) { return 10 - 9 * glm::clamp((40 - abs(x - 100)) / 10, 0.f, 1.f); };
        const RoadRibbons r({ line({ 0, 10, 100 }, { 200, 10, 100 }, 4), line({ 100, 1, 0 }, { 100, 1, 200 }, 4) });
        const auto part = r.build({ 0, 0 }, ground);
        int rails = 0, legs = 0;
        bool finite = true, unit = true, clear = true, rightRails = true;
        for (const auto& v : part.mesh.vertices)
        {
            const vec3 at = part.mesh.origin + v.position;
            finite &= isfinite(at.x + at.y + at.z), unit &= abs(glm::length(v.normal) - 1) < .01f;
            if (v.material == RoadRibbons::Rail) rails++, rightRails &= at.x > 45 && at.x < 155 && abs(at.z - 100) < 4;
        }
        for (const auto& s : part.solids)
            if (s.shape.outline.size() == 8) legs++, clear &= abs(s.place.positionAndScale.x - 100) > 5;
        ck("its mesh is whole", finite && unit);
        ck("railings where it is high up", rails > 0 && rightRails);
        ck("legs, but none on the road below", legs > 0 && clear);
        ck("one goes over it", abs(r.topAt({ 100, 100 }, 1000)->height - 10 - UP) < .01f);
        ck("and under it", abs(r.topAt({ 100, 100 }, 5)->height - 1 - UP) < .01f);
        ck("with room above", r.undersideAbove({ 100, 100 }, 4) > 7.5f && r.undersideAbove({ 100, 100 }, 4) < 9.5f);
        ck("all of it is in some chunk", r.chunks().size() == 1);
    }
    struct Case {
        const char* name;
        vector<RibbonLine> lines;
    };
    const vec3 o(100, 20, 100);
    const vec2 level(0), hill(.12f, -.07f);
    for (const Case& c : { Case{ "a T", { arm(o, 0, 120, 5, level), arm(o, 180, 120, 5, level), arm(o, 90, 120, 4, level) } },
                           Case{ "a T on a hillside", { arm(o, 0, 120, 5, hill), arm(o, 180, 120, 5, hill), arm(o, 90, 120, 4, hill) } },
                           Case{ "a fork in a bend on a hillside", { arm(o, 10, 160, 5, hill, .008f), arm(o, 185, 160, 5, hill, -.006f), arm(o, 38, 160, 4, hill, -.01f) } },
                           Case{ "a slanting crossing on a hillside", { arm(o, 20, 120, 6, hill), arm(o, 75, 120, 4, hill), arm(o, 200, 120, 6, hill), arm(o, 260, 120, 4, hill) } },
                           Case{ "five roads", { arm(o, 0, 120, 4, hill), arm(o, 70, 120, 4, hill), arm(o, 140, 120, 4, hill), arm(o, 215, 120, 4, hill), arm(o, 290, 120, 4, hill) } },
                           Case{ "a broad road that parts into two", { arm(o, 180, 120, 11, hill), arm(o, -14, 160, 6, hill), arm(o, 14, 160, 6, hill) } },
                           Case{ "a narrow road that goes on as a wide one", { arm(o, 180, 120, 4, hill), arm(o, 0, 120, 9, hill) } } })
    {
        const RoadRibbons r(c.lines);
        const Smoothness s = smoothness(r, { 100, 100 }, 70);
        const auto part = r.build({ 0, 0 }, [](float, float) { return 0.f; });
        // Nothing it draws of the top lies anywhere else than where one stands
        float apart = 0;
        int tops = 0, rails = 0;
        for (const auto& v : part.mesh.vertices)
        {
            const vec3 at = part.mesh.origin + v.position;
            rails += v.material == RoadRibbons::Rail;
            if (v.material != RoadRibbons::Road || r.toEdge({ at.x, at.z }, 8) > -1.15f) continue;
            const auto top = r.topAt({ at.x, at.z }, at.y + 2);
            apart = max(apart, top ? abs(top->height - at.y) : 99.f), tops++;
        }
        // What is solid below it must not come up through it
        float out = -9;
        for (const auto& solid : part.solids)
        {
            const auto& o = solid.shape.outline;
            const glm::quat turn(solid.place.rotation.w, solid.place.rotation.x, solid.place.rotation.y, solid.place.rotation.z);
            for (float u = 0; u <= 1; u += .25f)
                for (float w = 0; w <= 1; w += .25f)
                {
                    const vec2 at = glm::mix(o[0], o[2], vec2(u, w));
                    const vec3 p = vec3(solid.place.positionAndScale) + turn * vec3(at.x, solid.shape.top + solid.place.stretchAndRise.y * at.x, at.y);
                    const auto top = r.topAt({ p.x, p.z }, 1000);
                    if (solid.shape.top <= 0 && o.size() == 4 && top) out = max(out, p.y - top->height);
                }
        }
        printf("      %s: %d places, holes %d, slope jumps %.4f, steps %.4f, slope off by %.4f, drawn off by %.3f\n", c.name, s.places, s.holes, s.slope, s.step, s.wrong, apart);
        const auto check = [&](const char* what, bool ok) { ck((string(c.name) + ": " + what).c_str(), ok); };
        check("no holes", s.places > 1000 && s.holes == 0);
        check("its slope never jumps", s.slope < .006f && s.step < .012f);
        check("and is the one it has, but for a few millimetres at a cut", s.wrong * .05f < .006f);
        check("it is drawn where one stands", tops > 100 && apart < .03f);
        check("nothing solid comes up through it", out > -9 && out < -.1f);
        check("high up it has railings all around", rails > 0 && r.crowded() == 0 && r.junctions() == 1);
    }
    ck("no ribbons at all is fine", RoadRibbons().empty() && !RoadRibbons().topAt({ 0, 0 }, 1000) && RoadRibbons().toEdge({ 0, 0 }, 8) == 8);
    return bad ? 1 : 0;
}
