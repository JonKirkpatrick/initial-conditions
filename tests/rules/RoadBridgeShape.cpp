/**
 * @file RoadBridgeShape.cpp
 * @brief The bridges of the map's roads: where one stands on them, their ramps, railings and columns.
 *
 * The argument is the terrain's manifest.
 */

#include "environment/RoadBridge.h"
#include <cmath>
#include <cstdio>
using namespace std;
using glm::vec2, glm::vec3;

int bad = 0;

void ck(const char* name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    bad += !ok;
}

int main(int, char** arguments)
{
    // Ground at 10 m with a cutting 60 m wide, 6 m deep, and a road 10 m wide along the bottom of it
    const RoadBridge::Surroundings land{
        [](float x, float) { return 10 - 6 * glm::clamp((34 - abs(x)) / 4, 0.f, 1.f); },
        [](float x, float) { return min(abs(x) - 5, 8.f); } };
    const vector<RoadBridgeLine> one{ { "High Street", 8, true, { { -40, 10, 0 }, { 0, 11, 0 }, { 40, 10, 0 } } } };
    {
        const RoadBridge b(one, 0, land);
        const auto middle = b.deckAt({ 0, 3 }), quarter = b.deckAt({ -20, 0 });
        ck("the deck goes through its points", middle && abs(middle->height - 11) < .01f && quarter && abs(quarter->height - 10.5f) < .01f);
        ck("it leans the way it climbs", quarter->normal.x < -.01f && quarter->normal.y > .99f);
        ck("there is none beside it or past its ends", !b.deckAt({ 0, 5 }) && !b.deckAt({ 45, 0 }) && !b.deckAt({ 0, 200 }));
        ck("no long ramp where the ground is level with it", b.length() < 84);
        bool clear = !b.m_columns.empty(), stands = true;
        for (const auto& c : b.m_columns) clear &= abs(c.at.x) > 5 + c.radius, stands &= c.bottom < land.height(c.at.x, c.at.y) && c.top < b.heightBeside(c.at) - .9f && c.top > b.heightBeside(c.at) - 2;
        ck("columns stand beside the road below", clear);
        ck("they reach from the ground to the deck", stands);

        bool below = true;
        int rails = 0;
        for (const auto& s : b.solids())
        {
            if (s.shape.top > 1) rails++;
            else below &= s.place.positionAndScale.y + s.shape.top < 11 - .25f;
        }
        ck("railings on both sides all along", rails == 2 * int(b.m_nodes.size() - 1));
        ck("nothing else reaches up to the deck", below);
        const auto mesh = b.mesh();
        bool sound = !mesh.indices.empty();
        for (const auto& v : mesh.vertices) sound &= isfinite(v.position.x + v.position.y + v.position.z) && abs(glm::length(v.normal) - 1) < .01f && v.material < RoadBridge::SURFACES;
        for (const auto i : mesh.indices) sound &= i < mesh.vertices.size();
        ck("its mesh is sound", sound);
    }
    {
        // Ends 3 m up in the air
        const vector<RoadBridgeLine> high{ { "", 2.4f, false, { { -20, 13, 60 }, { 20, 13, 60 } } } };
        const RoadBridge::Surroundings flat{ [](float, float) { return 10.f; }, [](float, float) { return 8.f; } };
        const RoadBridge b(high, 0, flat);
        ck("a ramp leads down to the ground at either end", abs(b.m_nodes.front().at.y - 10) < .4f && abs(b.m_nodes.back().at.y - 10) < .4f);
        ck("it is no steeper than steps", b.length() > 40 + 2 * 2.7f / .34f);
        const RoadBridge::Surroundings street{ flat.height, [](float x, float) { return x > 21 ? -4.f : 8.f; } };
        const RoadBridge turned(high, 0, street);
        ck("a path's ramp turns aside rather than onto a street", turned.m_nodes.back().at.x < 21.1f && turned.length() > b.length() - 5);
    }
    {
        // Two that share an end in the air, and one that joins them from the side
        vector<RoadBridgeLine> three{ { "", 8, true, { { -40, 10, 0 }, { 0, 11, 0 } } }, { "", 8, true, { { 0, 11, 0 }, { 40, 10, 0 } } },
                                      { "", 6, true, { { -20, 10.5f, 0 }, { -20, 10.5f, 40 } } } };
        const RoadBridge a(three, 0, land), side(three, 2, land);
        ck("no ramp where another bridge goes on", !a.m_grounded[1] && a.m_grounded[0] && abs(a.m_nodes.back().at.x) < .01f);
        const auto railAt = [](const RoadBridge& b, float along, int which)
        {
            for (size_t i = 0; i + 1 < b.m_nodes.size(); i++) if (b.m_nodes[i + 1].along > along) return bool(b.m_rails[i * 2 + which]);
            return false;
        };
        const float at = a.m_nodes.front().at.x;
        ck("no railing across the way from one to the other", !railAt(a, -20 - at, 1) && railAt(a, -20 - at, 0) && railAt(a, -34 - at, 1));
        ck("nor on the one that joins, until it is clear of the first", !railAt(side, 1, 0) && !railAt(side, 1, 1) && railAt(side, 20, 0) && railAt(side, 20, 1));
    }

    const auto lines = loadRoadBridges(arguments[1]);
    printf("%zu bridges in the manifest\n", lines.size());
    ck("the manifest's bridges load", lines.size() > 100);
    bool good = true;
    for (size_t i = 0; i < lines.size(); i++)
    {
        const RoadBridge b(lines, i, { [](float, float) { return 0.f; }, [](float, float) { return 8.f; } });
        for (const vec3& p : lines[i].points)
        {
            const auto deck = b.deckAt({ p.x, p.z });
            // Points at the very ends may count as past them
            if (!deck) good &= glm::distance(p, lines[i].points.front()) < .2f || glm::distance(p, lines[i].points.back()) < .2f;
            else good &= abs(deck->height - p.y) < .6f;
        }
    }
    ck("every one can be stood on at each of its points", good);
    return bad != 0;
}
