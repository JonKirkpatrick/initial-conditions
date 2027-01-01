/**
 * @file LocationRules.cpp
 * @brief Regions as Landfall counts them, the list of locations, where a game begins, and the map of the world.
 */

#include "environment/Locations.h"
#include "environment/RegionInfo.h"
#include "environment/WorldMap.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <format>
#include <functional>
#include <unistd.h>
using namespace std;
namespace fs = std::filesystem;

int bad = 0;

void ck(const char* name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    bad += !ok;
}

/// Land with a height for every place, as Landfall makes it.
fs::path makeLand(const fs::path& file, int side, const function<float(float, float)>& height, const function<float(float)>& road = {}, const string& id = "one", const string& title = "Land",
                  const string& outline = "[64.2,-22.1,64.1,-21.9]")
{
    RegionWriter region(file);
    const auto add = [&](const char* kind, int row, int col, const auto& values, RegionPacking packing)
    {
        const auto* bytes = reinterpret_cast<const uint8_t*>(values.data());
        region.add({ { kind, row, col }, { bytes, bytes + values.size() * sizeof(values[0]) }, packing });
    };
    for (int row = 0; row < side; row++)
        for (int col = 0; col < side; col++)
        {
            vector<float> heights;
            for (int z = 0; z < 257; z++)
                for (int x = 0; x < 257; x++) heights.push_back(height(col * 1024 + x * 4.0f, row * 1024 + z * 4.0f));
            add("HGHT", row, col, heights, RegionPacking::Numbers);
            if (!road) continue;
            vector<uint8_t> roads;
            for (int z = 0; z < 513; z++)
                for (int x = 0; x < 513; x++) roads.push_back(uint8_t(lround((clamp(road(col * 1024 + x * 2.0f), -8.0f, 8.0f) + 8) / 16 * 255))), roads.push_back(255);
            add("ROAD", row, col, roads, RegionPacking::Deflated);
        }
    const string last = to_string(side - 1);
    add("INFO", 0, 0, R"({"id":")" + id + R"(","title":")" + title + R"(","outline":)" + outline + R"(,"land":{"name":"Land","worldOriginLatLon":[64.2,-22.1],"channels":["height","roads","water"],)"
        R"("tileBoundsUpperLeft":{"row":0,"col":0},"tileBoundsLowerRight":{"row":)" + last + R"(,"col":)" + last + "}}}", RegionPacking::Deflated);
    region.finish();
    return file;
}

int main()
{
    const fs::path here = fs::temp_directory_path() / ("locations_for_a_test_" + to_string(getpid()));
    fs::remove_all(here);
    fs::create_directories(here / "mine");
    ofstream(here / "new_location.txt") << "Player 6 18 1 1 {place}\nFacing {facing}\n{vehicles}";
    const fs::path before = fs::current_path();
    fs::current_path(here);

    // Regions
    const auto metres = Region::metresPerDegree(64.1);
    ck("a degree is as long as in Landfall", abs(metres.x - 111478.88979844666) < 1e-6 && abs(metres.y - 48756.79269985228) < 1e-6);
    Region region{ .title = "Reykjavík", .name = "Reykjavik", .north = 64.2, .west = -22.1, .rows = 12, .cols = 10 };
    const auto edges = region.outline();
    ck("a region is as large as its tiles", abs((edges[0] - edges[2]) * Region::metresPerDegree(region.scaleLatitude()).x - 12 * 1024) < 1e-3 && edges[3] > edges[1]);
    ck("a good one has no problem", region.problem().empty());
    const auto with = [&](auto change) { Region other = region; change(other); return !other.problem().empty(); };
    ck("too large, too small, over the edge, by the pole or without a name is one",
       with([](Region& r) { r.rows = 61; }) && with([](Region& r) { r.cols = 1; }) && with([](Region& r) { r.west = 179.95; })
           && with([](Region& r) { r.north = 86; }) && with([](Region& r) { r.name = ""; }));
    ck("the recipe has what Landfall needs", region.recipe().contains("name = \"Reykjavik\"\ntitle = \"Reykjavík\"\n") && region.recipe().contains("rows = [0, 11]") && region.recipe().contains("west = -22.100000"));

    { Region other = region; other.title = "A \"b\" \\ c\n"; ck("whatever it is called", other.recipe().contains("title = \"A \\\"b\\\" \\\\ c\"\n")); }
    ck("names lose what files don't like", Locations::nameFor("St. John's") == "StJohns" && Locations::nameFor("Reykjavík") == "Reykjavik" && Locations::nameFor("Łódź") == "Lodz");
    ck("begin with a letter", Locations::nameFor("100 Mile House") == "Place100MileHouse");
    ck("can be empty, and are never too long", Locations::nameFor("東京 \"../..\"").empty() && Locations::nameFor(string(90, 'a')).size() == 40);

    // The list
    ofstream(here / "level.txt") << "Terrain nowhere\n";
    ofstream(here / "land.json") << "{}";
    ofstream(here / "shipped.json") << R"([{"name":"StJohns","title":"St. John's","level":")" + (here / "level.txt").string() + R"(","terrain":")" + (here / "land.json").string()
        + R"("},{"name":"Gone","title":"Gone","level":"nowhere.txt","terrain":"nowhere.json"},{"title":3},5])";
    Locations list(here / "shipped.json", here / "mine");
    ck("the list leaves out what has no files, and nonsense", list.all().size() == 1 && list.all()[0].title == "St. John's");
    ck("names are taken whatever their case", list.isTaken("STJOHNS") && !list.isTaken("Reykjavik"));
    const auto pack = [&](const string& title, const string& file, const string& id)
    { makeLand(here / "mine" / file, 1, [](float, float) { return 5.0f; }, {}, id, title, format("[{},{},{},{}]", edges[0], edges[1], edges[2], edges[3])); };
    pack("Reykjavík", "Reykjavik.region", "xyz");
    pack("Akureyri", "One from a friend.region", "abc");
    fs::copy_file(here / "mine/One from a friend.region", here / "mine/The same again.region");
    ofstream(here / "mine/Broken.region") << "nonsense";
    list.load();
    ck("every region in the folder is a location, by its title", list.all().size() == 3 && list.all()[1].title == "Akureyri" && list.all()[2].title == "Reykjavík" && list.all()[2].outline == edges);
    ck("once, and not if it is damaged", ranges::count(list.all(), "abc", &Location::id) == 1);
    ck("it knows its size", list.all()[2].rows == 1 && list.all()[2].bytes == fs::file_size(here / "mine/Reykjavik.region") && list.all()[2].isRegion() && !list.all()[0].isRegion());
    ck("names of files are taken too, even of damaged ones", list.isTaken("reykjavik") && list.isTaken("broken") && !list.isTaken("Akureyri2"));
    list.remove(list.all()[2]);
    ck("one can be deleted, and the others stay", list.all().size() == 2 && !fs::exists(here / "mine/Reykjavik.region") && fs::exists(here / "mine/One from a friend.region") && !list.isTaken("Reykjavik"));
    bool refused = false;
    try { list.remove(list.all()[0]); } catch (const exception&) { refused = true; }
    ck("but not those of the game", refused && fs::exists(here / "level.txt") && list.all().size() == 2);

    // Where to begin
    const auto shore = makeLand(here / "shore.region", 3, [](float x, float) { return clamp((x - 1500) * 0.05f, -10.0f, 40.0f); }, [](float x) { return abs(x - 1600) - 12.0f; });
    const auto start = findStart(TerrainManifest::loadFromFile(shore));
    ck("there is a place by the shore", start && start->water);
    if (start && start->water)
    {
        printf("  at %.0f %.0f, water at %.0f %.0f\n", start->place.x, start->place.y, start->water->x, start->water->y);
        const float height = (start->place.x - 1500) * 0.05f;
        ck("dry, and with water within reach", height > 1.0f && start->water->x < 1500 && glm::distance(start->place, *start->water) < 75);
        ck("off the road", abs(start->place.x - 1600) > 16);
        ck("and not at the far end", abs(start->place.y - 1536) < 600);
        const string level = levelFor("PlantSeed {seed}\nPlayer 1 {place}\nFacing {facing}\n{vehicles}End 1\n", region.name, *start);
        ck("the level is filled in", !level.contains('{') && level.contains("Watercraft") && level.contains("Biplane"));
        ck("and one looks at the water", level.contains("Facing -90\n"));
    }
    const auto inland = findStart(TerrainManifest::loadFromFile(makeLand(here / "inland.region", 2, [](float x, float z) { return 300 + (x < 1024 ? 2.0f * abs(fmod(x + z, 40.0f) - 20) : 0.0f); })));
    ck("without a shore it is level ground", inland && !inland->water && inland->place.x > 1000);
    ck("then there is no watercraft", inland && !levelFor("{vehicles}", region.name, *inland).contains("Watercraft"));
    ck("in the open sea there is none", !findStart(TerrainManifest::loadFromFile(makeLand(here / "sea.region", 1, [](float, float) { return -20.0f; }))));
    ck("a region straight from Landfall gets a level all the same", levelIn(TerrainManifest::loadFromFile(shore)).contains("Watercraft") && levelIn(TerrainManifest::loadFromFile(here / "sea.region")).contains("Player"));

    // The map
    ofstream(here / "world.json") << R"({"steps":10,"land":[[[0,0,200,0,0,200,-200,0],[50,50,100,0,0,100,-100,0]]],"lakes":[[[20,20,20,0,0,20,-20,0]]],"places":[["Big York","A",10,10,0],["York","B",18,18,5]]})";
    WorldMap world;
    ck("the map loads", world.load(here / "world.json") && !world.load(here / "nowhere.json"));
    MapView view{ .middle = { 10, 10 }, .scale = 10, .size = { 400, 300 } };
    const auto land = world.paint(view);
    const auto at = [&](double lat, double lon) { const auto p = view.toScreen({ lat, lon }); return int(land[size_t(p.y) * 400 + size_t(p.x)]); };
    ck("land is land, the sea is not", at(18, 10) == 255 && at(10, 25) == 0 && at(24, 10) == 0);
    ck("a hole in the land is water, and so is a lake", at(10, 10) == 0 && at(3, 3) == 0);
    double sum = 0;
    for (const auto share : land) sum += share / 255.0;
    printf("  %.0f pixels of land\n", sum);
    ck("and all of it is as large as it should be", abs(sum - (200 * 200 - 100 * 100 - 20 * 20)) < 250);
    view.scale = 200;
    const auto under = view.toMap({ 100, 60 });
    view.zoom(1.7, { 100, 60 });
    ck("zooming keeps what is under the mouse", glm::distance(view.toMap({ 100, 60 }), under) < 1e-4);
    ck("towns are found by how they begin first", world.find("yOR", 5).size() == 2 && world.find("yor", 5)[0]->name == "York" && world.find("", 5).empty());
    ck("and by where they are", world.nearestTown({ 18.1, 18.1 }, 60)->name == "York" && !world.nearestTown({ 0, 0 }, 60));

    fs::current_path(before);
    fs::remove_all(here);
    printf("%d failures\n", bad);
    return bad != 0;
}
