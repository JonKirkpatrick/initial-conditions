/**
 * @file PlantGrowing.cpp
 * @brief Plants that grow by themselves: always the same ones, only where the rules allow, and not in each other.
 */

#include "environment/PlantGrowth.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
using namespace std;

int bad = 0;

void ck(const char* name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    bad += !ok;
}

PlantKind kind(PlantGrowthRules rules)
{
    PlantKind k;
    k.growth = rules;
    return k;
}

// Hills with the sea between them
float land(float x, float z) { return 30 * sin(x * .008f) * cos(z * .006f) + 12 * sin(x * .03f + z * .02f) + 8; }

float steepness(float x, float z)
{
    return glm::degrees(atan(hypot(land(x + 3, z) - land(x - 3, z), land(x, z + 3) - land(x, z - 3)) / 6));
}

int main()
{
    const PlantGround ground{land, 4.5f};
    const PlantGrowth growth({kind({.size = PlantSize::Tree, .perHectare = 100, .height = {3, 30}, .slope = {0, 12}, .woods = {.4f, 1}, .scale = {.8f, 1.2f}, .patches = 150}),
                              kind({.size = PlantSize::Tree, .perHectare = 60, .height = {10, 60}, .slope = {8, 30}}),
                              kind({.size = PlantSize::Plant, .perHectare = 800, .height = {.1f, 3}, .nearWater = 15}),
                              kind({.size = PlantSize::Plant, .perHectare = 300, .slope = {0, 8}, .inHollows = true}),
                              PlantKind{}}, 7);

    vector<WildPlant> trees, plants;
    const auto all = [&](const PlantGrowth& from, PlantSize size, int cells, const vector<KeepClear>& clear = {})
    {
        vector<WildPlant> found;
        for (int z = -cells; z < cells; z++)
            for (int x = -cells; x < cells; x++)
            {
                const auto some = from.grow(size, {x, z}, ground, clear);
                found.insert(found.end(), some.begin(), some.end());
            }
        return found;
    };
    trees = all(growth, PlantSize::Tree, 12), plants = all(growth, PlantSize::Plant, 24);
    map<size_t, int> count;
    for (const auto& list : {trees, plants}) for (const auto& p : list) count[p.kind]++;
    printf("  trees %d and %d, plants %d and %d\n", count[0], count[1], count[2], count[3]);
    ck("each kind grows somewhere", count[0] > 1000 && count[1] > 1000 && count[2] > 200 && count[3] > 40);
    ck("one without rules never does", count[4] == 0);

    bool grounded = true, dry = true, rules = true, sizes = true;
    for (const auto& list : {trees, plants})
        for (const auto& p : list)
        {
            const float x = p.position.x, z = p.position.z, above = p.position.y - 4.5f, steep = steepness(x, z), woods = growth.woodsAt({x, z});
            grounded &= p.position.y == land(x, z), dry &= above > 0;
            sizes &= p.variety >= 0 && p.variety <= 1 && p.scale >= .8f && p.scale <= (p.kind == 0 ? 1.2f : 1.1f);
            if (p.kind == 0) rules &= above >= 3 && above <= 30 && steep <= 12.01f && woods >= .4f;
            if (p.kind == 1) rules &= above >= 10 && above <= 60 && steep >= 7.99f && steep <= 30.01f;
            float lowest = 99, sum = 0;
            for (int i = 0; i < 8; i++)
            {
                const float r = p.kind == 2 ? 15 : 24, h = land(x + r * cos(i * .785398f), z + r * sin(i * .785398f));
                lowest = min(lowest, h), sum += h;
            }
            if (p.kind == 2) rules &= above <= 3 && lowest < 4.6f;
            if (p.kind == 3) rules &= steep <= 8.01f && sum / 8 > p.position.y + .2f;
        }
    ck("all stand on the ground", grounded);
    ck("and none in the sea", dry);
    ck("heights, slopes, woods, water and hollows are as asked", rules);
    ck("so are their sizes", sizes);

    float nearest = 99;
    sort(trees.begin(), trees.end(), [](auto& a, auto& b) { return a.position.x < b.position.x; });
    for (size_t i = 0; i < trees.size(); i++)
        for (size_t j = i + 1; j < trees.size() && trees[j].position.x - trees[i].position.x < 3; j++)
            nearest = min(nearest, glm::distance(trees[i].position, trees[j].position));
    printf("  the nearest two trees are %.2f m apart\n", nearest);
    ck("no trunk stands in another", nearest >= 2.39f);

    // Large trees keep their distance, and grow where the small ones of their kind do
    {
        const PlantGrowthRules young{.size = PlantSize::Tree, .perHectare = 40, .patches = 200}, old{.size = PlantSize::Tree, .perHectare = 25, .patches = 200, .room = 9};
        const auto look = [&](vector<size_t> patchesOf, bool prints)
        {
            vector<glm::vec2> small, large;
            for (const auto& p : all(PlantGrowth({kind(young), kind(old)}, 5, patchesOf), PlantSize::Tree, 12)) (p.kind == 0 ? small : large).push_back({p.position.x, p.position.z});
            float closest = 99, lonely = 0;
            for (size_t i = 0; i < large.size(); i++)
            {
                for (size_t j = i + 1; j < large.size(); j++) closest = min(closest, glm::distance(large[i], large[j]));
                lonely += none_of(small.begin(), small.end(), [&](auto s) { return glm::distance(s, large[i]) < 40; });
            }
            const float share = float(large.size()) / small.size();
            printf("  %zu large trees among %zu small ones, the nearest two %.1f m apart, %.0f%% by themselves\n", large.size(), small.size(), closest, lonely / large.size() * 100);
            if (prints)
            {
                ck("large trees have room", closest >= 9);
                ck("there are about as many as asked", share > .5f && share < .8f);
            }
            return lonely / large.size();
        };
        const float together = look({0, 0}, true), apart = look({}, false);
        ck("they stand among their own kind", together < .15f && together < apart / 2);
    }

    // Everything grows around the rocks, also across the edges of cells
    {
        PlantKind rock = kind({.size = PlantSize::Rock, .perHectare = 12, .scale = {.5f, 2}});
        rock.radius = 2;
        const PlantGrowth ice({rock, kind({.size = PlantSize::Tree, .perHectare = 200}), kind({.size = PlantSize::Plant, .perHectare = 1500})}, 11);
        const auto rocks = all(ice, PlantSize::Rock, 4), trees = all(ice, PlantSize::Tree, 3), plants = all(ice, PlantSize::Plant, 10);
        float treeRoom = 99, plantRoom = 99, rockRoom = 99;
        for (const auto& r : rocks)
        {
            const auto gap = [&](const WildPlant& p) { return glm::distance(glm::vec2(p.position.x, p.position.z), glm::vec2(r.position.x, r.position.z)); };
            for (const auto& p : trees) treeRoom = min(treeRoom, gap(p) - 2 * r.scale);
            for (const auto& p : plants) plantRoom = min(plantRoom, gap(p) - 1.6f * r.scale);
            for (const auto& p : rocks) if (&p != &r) rockRoom = min(rockRoom, gap(p));
        }
        printf("  %zu rocks at least %.1f m apart; trees keep %.2f m from their sides, plants %.2f m\n", rocks.size(), rockRoom, treeRoom, plantRoom);
        ck("nothing grows through a rock", rocks.size() >= 50 && treeRoom >= .999f && plantRoom >= -.001f && rockRoom >= 7);

        // A clearing beyond the edge takes a rock away for all cells alike
        bool alike = true;
        for (const auto& r : rocks)
        {
            const vector<KeepClear> clear{{{r.position.x + 5, r.position.z}, 5, 0}};
            const glm::ivec2 home(glm::floor(glm::vec2(r.position.x, r.position.z) / 128.f));
            const auto left = ice.grow(PlantSize::Rock, home, ground, clear);
            alike &= none_of(left.begin(), left.end(), [&](const auto& p) { return p.position == r.position; });
        }
        ck("rocks leave clearings free", alike);
    }

    const auto same = [](const vector<WildPlant>& a, const vector<WildPlant>& b)
    { return equal(a.begin(), a.end(), b.begin(), b.end(), [](auto& p, auto& q) { return p.position == q.position && p.kind == q.kind && p.scale == q.scale && p.yaw == q.yaw; }); };
    const auto once = growth.grow(PlantSize::Tree, {3, -2}, ground, {}), again = growth.grow(PlantSize::Tree, {3, -2}, ground, {});
    ck("a cell grows the same again", !once.empty() && same(once, again));
    PlantGrowth other({kind({.size = PlantSize::Tree, .perHectare = 100})}, 8), like({kind({.size = PlantSize::Tree, .perHectare = 100})}, 9);
    ck("another seed grows another wood", !same(other.grow(PlantSize::Tree, {3, -2}, ground, {}), like.grow(PlantSize::Tree, {3, -2}, ground, {})));

    const vector<KeepClear> clear{{{200, 100}, 40, 10}, {{-300, 50}, 5, 0}};
    const auto kept = all(growth, PlantSize::Tree, 12, clear);
    bool free = true;
    for (const auto& p : kept) for (const auto& c : clear) free &= glm::distance(c.centre, {p.position.x, p.position.z}) >= c.ofTrees;
    // A road along x = 10, 6 m wide
    PlantGround crossed = ground;
    crossed.toRoad = [](float x, float) { return min(abs(x - 10) - 3, 8.0f); };
    float treeRoad = 99, plantRoad = 99;
    size_t besides = 0, usual = 0;
    for (int z = -40; z < 40; z++)
    {
        for (const auto& p : growth.grow(PlantSize::Tree, {0, z}, crossed, {})) treeRoad = min(treeRoad, crossed.toRoad(p.position.x, 0)), besides++;
        for (const auto& p : growth.grow(PlantSize::Plant, {0, z}, crossed, {})) plantRoad = min(plantRoad, crossed.toRoad(p.position.x, 0)), besides++;
        usual += growth.grow(PlantSize::Tree, {0, z}, ground, {}).size() + growth.grow(PlantSize::Plant, {0, z}, ground, {}).size();
    }
    printf("beside the road: trees %.1f m, plants %.1f m away, %zu of %zu left\n", treeRoad, plantRoad, besides, usual);
    ck("nothing grows on a road", treeRoad >= 2.5f && plantRoad >= .3f && besides < usual && besides > usual / 2);

    // West of x = 0 lies a field, and east of it a wood. Nobody knows what is north of z = -512
    {
        CoverKind field, wood;
        field.woods = {0, .1f}, field.trees = 0, field.plants = .5f;
        wood.woods = {.6f, 1};
        const CoverKind unknown;
        PlantGround covered = ground;
        covered.cover = [&](float x, float z) -> const CoverKind& { return z < -512 ? unknown : x < 0 ? field : wood; };
        size_t inField = 0, inWood = 0, wild = 0, west = 0, east = 0;
        bool   same = true;
        for (int z = -8; z < 8; z++)
            for (int x = -8; x < 8; x++)
            {
                const auto some = growth.grow(PlantSize::Tree, {x, z}, covered, {}), usually = growth.grow(PlantSize::Tree, {x, z}, ground, {});
                if (z < -5) same &= some.size() == usually.size();
                if (z < -3) continue; // The edge of what is known wavers too
                wild += x >= 0 ? usually.size() : 0;
                for (const auto& p : some) (p.position.x > 0 ? inWood : inField) += p.position.x > 0 || p.position.x < -14.01f;
            }
        for (float z = -400; z < 1000; z += 5) west += growth.coverAt({-3, z}, covered).trees > 0, east += growth.coverAt({3, z}, covered).trees == 0;
        printf("  %zu trees in the wood where %zu would grow by themselves, %zu in the field; the edge is further west in %zu places and further east in %zu of 280\n", inWood, wild, inField, west, east);
        ck("trees grow in woods and not in fields", inField == 0 && inWood > wild);
        ck("the edge between them is not straight", west > 30 && east > 30);
        ck("where nothing is known, all is as before", same);
    }

    ck("places are left free, and nothing else changes", free && kept.size() < trees.size() && kept.size() > trees.size() * .97);
    return bad != 0;
}
