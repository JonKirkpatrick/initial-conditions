/**
 * @file PlantRules.cpp
 * @brief Reading the files about plants and about what covers the land, and gusts that never jump.
 */

#include "environment/Cover.h"
#include "environment/Plants.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <algorithm>
using namespace std;

int bad = 0;

void ck(const char* name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    bad += !ok;
}

int main(int, char** arguments)
{
    const PlantKinds kinds = loadPlantKinds(arguments[1]);
    ck("grass and rushes bend", kinds.contains("LongGrass") && kinds.contains("Bulrushes") && kinds.at("LongGrass").bends > 0 && kinds.at("Bulrushes").bends > 0);

    const char* path = "plants_test.json";
    ofstream(path) << R"({ "Good": { "bends": 0.1 }, "Still": {}, "Backwards": { "bends": -1 }, "Odd": { "sways": 1 }, "Wrong": 5, "Text": { "bends": "far" } })";
    const PlantKinds mixed = loadPlantKinds(path);
    ck("what is wrong is left out, and the rest stays", mixed.size() == 2 && mixed.at("Good").bends == .1f && mixed.at("Still").bends == 0);
    ofstream(path) << "{ nonsense";
    ck("a broken file gives nothing", loadPlantKinds(path).empty() && loadPlantKinds("no such file").empty());
    remove(path);

    int trees = 0, plants = 0, rocks = 0;
    for (const auto& [name, kind] : kinds)
        if (kind.growth) ++(kind.growth->size == PlantSize::Tree ? trees : kind.growth->size == PlantSize::Rock ? rocks : plants);
    ck("eleven trees, six plants and five rocks grow by themselves", trees == 11 && plants == 6 && rocks == 5);
    ofstream(path) << R"({ "Good": { "grows": { "size": "tree", "perHectare": 5, "height": [1, 9], "woods": [0.5, 1] } },
        "Size": { "grows": { "size": "huge", "perHectare": 5 } }, "Missing": { "grows": { "size": "tree" } }, "Order": { "grows": { "size": "tree", "perHectare": 5, "slope": [9, 1] } },
        "Short": { "grows": { "size": "tree", "perHectare": 5, "height": [1] } }, "Unknown": { "grows": { "size": "tree", "perHectare": 5, "soil": 1 } } })";
    const PlantKinds rules = loadPlantKinds(path);
    ck("rules that are wrong are left out", rules.size() == 1 && rules.at("Good").growth->height.most == 9 && rules.at("Good").growth->woods.least == .5f && rules.at("Good").growth->slope.most == 25);
    ofstream(path) << R"({ "Old": { "grows": { "size": "tree", "perHectare": 5, "with": "Young", "room": 9 } }, "Young": { "grows": { "size": "tree", "perHectare": 5 } },
        "Lost": { "grows": { "size": "tree", "perHectare": 5, "with": "Nobody" } }, "Wide": { "grows": { "size": "tree", "perHectare": 5, "room": 50 } } })";
    const PlantKinds old = loadPlantKinds(path);
    ck("company and room are read", old.size() == 3 && old.at("Old").growth->with == "Young" && old.at("Old").growth->room == 9 && old.at("Lost").growth->with.empty());
    remove(path);

    const CoverKinds covers = loadCoverKinds(arguments[2]);
    const auto cover = [&](Cover which) { return covers[static_cast<size_t>(which)]; };
    ck("woods are denser than towns, and those than fields", cover(Cover::Woods).woods.least > cover(Cover::Town).woods.least && cover(Cover::Town).woods.most > cover(Cover::Field).woods.most);
    ck("marshes are wet, and what is unknown stays as it is", cover(Cover::Marsh).isWet && cover(Cover::Unknown).trees == 1 && cover(Cover::Unknown).tint == glm::vec3(1) && cover(Cover::Unknown).woods.most == 1);
    ofstream(path) << R"({ "field": { "trees": 0.25 }, "moon": {}, "town": { "trees": -1 }, "park": { "woods": [0.8, 0.2] }, "rock": { "bare": 2 }, "sand": { "tint": [1, 1] }, "ice": { "cold": true } })";
    const CoverKinds few = loadCoverKinds(path);
    ck("covers that are wrong are left out", few[size_t(Cover::Field)].trees == .25f && few[size_t(Cover::Town)].trees == 1 && few[size_t(Cover::Park)].woods.least == 0 && few[size_t(Cover::Rock)].bare == 0 && few[size_t(Cover::Sand)].tint == glm::vec3(1));
    ck("numbers from newer tiles count as unknown", &coverKind(few, 200) == &few[0] && &coverKind(few, 6) == &few[6]);
    remove(path);

    // An hour of wind that keeps changing
    for (float fps : {30.f, 144.f})
    {
        Gusts gusts;
        const auto apart = [](double a, double b, double round) { return abs(remainder(a - b, round)); };
        double furthest = 0, trembled = 0;
        bool stays = true;
        for (int i = 0; i < int(3600 * fps); ++i)
        {
            const float turn = i / fps * .01f, speed = 5 + 5 * sin(i / fps * .05f);
            const glm::vec2 last = gusts.offset();
            const float before = gusts.flutter();
            gusts.update(1 / fps, {cos(turn), sin(turn)}, speed);
            const glm::vec2 now = gusts.offset();
            furthest = max({furthest, apart(now.x, last.x, Gusts::REPEAT), apart(now.y, last.y, Gusts::REPEAT)});
            trembled = max(trembled, apart(gusts.flutter(), before, 6.2831853));
            stays &= now.x >= 0 && now.y >= 0 && now.x <= Gusts::REPEAT && now.y <= Gusts::REPEAT && gusts.flutter() >= 0 && gusts.flutter() < 6.2832f;
        }
        printf("  at %.0f fps: at most %.3f m and %.3f radians in a frame\n", fps, furthest, trembled);
        ck("gusts and trembling stay in their range", stays);
        ck("and never jump", furthest < 10.5 / fps && trembled < 1.6 / fps);
    }
    Gusts east;
    for (int i = 0; i < 600; ++i) east.update(1 / 60.f, {1, 0}, 4);
    ck("they go where the wind blows", abs(east.offset().x - 40) < .1f && east.offset().y == 0);
    return bad != 0;
}
