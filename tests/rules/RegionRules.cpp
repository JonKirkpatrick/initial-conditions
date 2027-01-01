/**
 * @file RegionRules.cpp
 * @brief Region files: what goes in comes out, changes are safe, and files that are damaged or mean harm do none.
 *
 * The argument is the folder of the repository, for tools/region.py, which reads and writes the same files.
 */

#include "environment/RegionFile.h"
#include "environment/RegionInfo.h"
#include "environment/TerrainManifest.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <random>
#include <unistd.h>
using namespace std;
namespace fs = std::filesystem;
using Bytes = vector<uint8_t>;

int bad = 0;

void ck(const char* name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    bad += !ok;
}

bool throws(const function<void()>& what)
{
    try { what(); }
    catch (const runtime_error&) { return true; }
    return false;
}

Bytes whole(const fs::path& path)
{
    ifstream file(path, ios::binary);
    return { istreambuf_iterator<char>(file), {} };
}

void put(const fs::path& path, const Bytes& bytes) { ofstream(path, ios::binary).write(reinterpret_cast<const char*>(bytes.data()), bytes.size()); }

Bytes text(const string& words) { return { words.begin(), words.end() }; }

int main(int, char** arguments)
{
    const fs::path here = fs::temp_directory_path() / ("regions_for_a_test_" + to_string(getpid()));
    fs::remove_all(here);
    fs::create_directories(here / "land/tiles");
    cerr.rdbuf(nullptr); // Much of this is about what goes wrong

    // Parts
    mt19937 random(5);
    Bytes noise(4000), hills(257 * 257 * 4);
    for (auto& byte : noise) byte = uint8_t(random());
    for (int i = 0; i < 257 * 257; i++)
    {
        const float h = 100 + 40 * sin(i * 0.01f);
        memcpy(&hills[4 * i], &h, 4);
    }
    const fs::path file = here / "a.region";
    {
        RegionWriter out(file);
        out.add({ { "NOIS" }, noise, RegionPacking::Plain });
        out.add({ { "NOIS", -3, 7 }, noise, RegionPacking::Numbers });
        out.add({ { "HGHT", 1, 2 }, hills, RegionPacking::Numbers });
        out.add({ { "NONE" }, {}, RegionPacking::Deflated });
        out.add({ { "LEVL" }, text("Facing 10\n"), RegionPacking::Deflated });
        ck("it is not there before it is complete", !fs::exists(file));
        out.finish();
    }
    ck("then it is, and nothing else", fs::exists(file) && !fs::exists(file.string() + ".new"));
    const RegionFile region(file);
    ck("what goes in comes out, however it is packed", region.read({ "NOIS" }, 4000) == noise && region.read({ "NOIS", -3, 7 }, 4000) == noise && region.read({ "HGHT", 1, 2 }, hills.size()) == hills
                                                           && region.read({ "NONE" }, 0) == Bytes());
    ck("a part that isn't there is none", !region.read({ "HGHT", 2, 1 }, 100) && !region.has({ "HGHT" }));
    ck("one that is larger than it may be counts as damaged", throws([&] { region.read({ "HGHT", 1, 2 }, hills.size() - 1); }));
    { RegionWriter unfinished(here / "b.region"); }
    ck("one that is given up leaves nothing", !fs::exists(here / "b.region") && !fs::exists(here / "b.region.new"));
    ck("and one that is there is not written over", throws([&] { RegionWriter again(file); again.finish(); }) && RegionFile(file).has({ "LEVL" }));

    // Changes
    const Bytes before = whole(file);
    RegionFile::replace(file, { { { "LEVL" }, text("Facing 20\n") }, { { "MORE", 1, 1 }, noise } });
    const RegionFile changed(file);
    ck("a part can be changed, and another added", changed.readText({ "LEVL" }, 100) == "Facing 20\n" && changed.read({ "MORE", 1, 1 }, 4000) == noise && changed.read({ "HGHT", 1, 2 }, hills.size()) == hills);
    ck("whoever had it open still sees the old one", region.readText({ "LEVL" }, 100) == "Facing 10\n");
    RegionFile::replace(file, { { { "LEVL" }, text("Facing 30\n") } });
    ck("and again", RegionFile(file).readText({ "LEVL" }, 100) == "Facing 30\n" && RegionFile(file).read({ "NOIS" }, 4000) == noise);

    const Bytes after = whole(file);
    const fs::path torn = here / "torn.region";
    Bytes half = after;
    copy(before.begin(), before.begin() + 80, half.begin());
    put(torn, half);
    ck("new parts that nothing points to yet do no harm", RegionFile(torn).readText({ "LEVL" }, 100) == "Facing 10\n");
    half = after;
    fill(half.begin() + 16 + 32, half.begin() + 16 + 64, 0x55); // Edition 3 is in the second place
    put(torn, half);
    ck("if the newest list is damaged, the one before counts", RegionFile(torn).readText({ "LEVL" }, 100) == "Facing 20\n");

    // Damage
    Bytes wrong = before;
    wrong[80 + 100] ^= 1; // In the first part
    put(torn, wrong);
    ck("damage to a part is noticed, and the others are fine", throws([&] { RegionFile(torn).read({ "NOIS" }, 4000); }) && throws([&] { RegionFile(torn).check(); }) && RegionFile(torn).readText({ "LEVL" }, 100) == "Facing 10\n");
    wrong = before, wrong[8] = 2;
    put(torn, wrong);
    ck("a newer version is refused", throws([&] { RegionFile whatever(torn); }));
    put(torn, text("PK, a zip file that somebody has given another name, and that is long enough to be a region in every other way"));
    ck("so is another kind of file, a folder, and nothing", throws([&] { RegionFile whatever(torn); }) && throws([&] { RegionFile whatever(here); }) && throws([&] { RegionFile whatever(here / "nowhere.region"); }));

    int read = 0, refused = 0;
    for (int i = 0; i < 3000; i++)
    {
        wrong = before;
        const bool isHead = i % 2;
        for (int k = 0; k < 1 + i % 4; k++) wrong[isHead ? random() % 80 : before.size() - 1 - random() % 250] = uint8_t(random());
        if (i % 5 == 0) wrong.resize(random() % wrong.size());
        put(torn, wrong);
        try { RegionFile(torn).check(), read++; }
        catch (const runtime_error&) { refused++; }
    }
    printf("  of 3000 damaged files %d could be read, and %d were refused\n", read, refused);
    ck("no damage does more than that", read + refused == 3000 && refused > 2000);

    // Land in both ways that the game can read it
    const string bounds = R"("name":"Hills","worldOriginLatLon":[64.2,-22.1],"tileBoundsUpperLeft":{"row":4,"col":0},"tileBoundsLowerRight":{"row":4,"col":1},"channels":["height","water"])";
    const string ribbons = R"("ribbons":[{"paved":true,"points":[[1,2,3,4,0],[9,2,3,4,0]]}])";
    ofstream(here / "land/land_manifest.json") << R"({"schemaVersion":2,"tileDirectory":"./tiles",)" << bounds << "," << ribbons << "}";
    put(here / "land/tiles/tile_4_0.bin", hills), put(here / "land/tiles/tile_4_1.bin", hills), put(here / "land/tiles/water_4_1.bin", hills);
    const fs::path packed = here / "Hills.region";
    const string   title = "Hills and \u00de\u00f3r";
    Bytes seen(4 + 3 * 2 * 1, 9);
    seen[0] = 2, seen[1] = 0, seen[2] = 1, seen[3] = 0;
    {
        RegionWriter out(packed);
        out.add({ { "INFO" }, text(R"({"id":"abc","title":")" + title + R"(","made":"2027-01-01","outline":[64.2,-22.1,64.1,-21.9],"credits":["Somebody"],"land":{)" + bounds + "}}") });
        out.add({ { "RIBN" }, text("{" + ribbons + "}") });
        out.add({ { "PICT" }, seen });
        out.add({ { "HGHT", 4, 0 }, hills, RegionPacking::Numbers }), out.add({ { "HGHT", 4, 1 }, hills, RegionPacking::Numbers }), out.add({ { "WATR", 4, 1 }, hills });
        out.finish();
    }
    const TerrainManifest land = TerrainManifest::loadFromFile(packed), folder = TerrainManifest::loadFromFile(here / "land/land_manifest.json");
    const auto isRight = [&](const TerrainManifest& one)
    {
        return one.name == "Hills" && one.tileBoundsLowerRight.row == 4 && one.readTile(TerrainChannel::HEIGHT, { 4, 1 }) == hills && one.readTile(TerrainChannel::WATER, { 4, 1 }) == hills
            && one.readTile(TerrainChannel::WATER, { 4, 0 }).empty() && one.readTile(TerrainChannel::COVER, { 4, 0 }).empty() && one.readHeights(TerrainChannel::HEIGHT, { 9, 9 }).empty();
    };
    ck("land is the same in a region and in a folder", isRight(land) && isRight(folder));
    ck("and so are its roads", ribbonsOf(packed).contains("[1,2,3,4,0]") && ribbonsOf(here / "land/land_manifest.json").contains("[1,2,3,4,0]"));
    const RegionInfo known = RegionInfo::of(*land.region);
    ck("a region knows what it is", known.title == title && known.name == "Hills" && known.rows == 1 && known.cols == 2 && known.author.empty() && known.credits == vector<string>{ "Somebody" });
    const RegionPicture picture = RegionPicture::of(*land.region);
    ck("and has a picture", picture.width == 2 && picture.height == 1 && picture.pixels == Bytes(6, 9));
    ck("it need not have a level", !levelOf(*land.region));

    // What does harm
    Bytes endless = hills;
    const float infinite = numeric_limits<float>::infinity();
    memcpy(&endless[400], &infinite, 4);
    RegionFile::replace(packed, { { { "HGHT", 4, 0 }, endless }, { { "HGHT", 4, 1 }, noise } });
    const TerrainManifest harmful = TerrainManifest::loadFromFile(packed);
    ck("heights that are no number, or too few, are left out", harmful.readHeights(TerrainChannel::HEIGHT, { 4, 0 }).empty() && harmful.readHeights(TerrainChannel::HEIGHT, { 4, 1 }).empty());
    const string about = land.region->readText({ "INFO" }, 100000);
    const auto with = [&](const string& from, const string& to)
    {
        string other = about;
        for (size_t at; (at = other.find(from)) != string::npos;) other.replace(at, from.size(), to);
        RegionFile::replace(packed, { { { "INFO" }, text(other) } });
        return throws([&] { TerrainManifest::loadFromFile(packed), RegionInfo::of(RegionFile(packed)); });
    };
    ck("bounds and places that make no sense are refused", with("\"row\":4", "\"row\":2000000000") && with("64.2", "640.2") && with("\"Hills and", "[] \"") && with("\"id\"", "\"no\"") && !with("x", "x"));

    const string level = "Terrain /etc/passwd\nPlayer 6.0 18.0 1.72 0.20 2427 4602\nProps ../secret.json\nProps /etc/x.json\nProps ./mine.json\nCritters critters.json\nAnimals Hare 8\n"
                         "Animals Deer 100000000\nAnimals Deer -5\nWalker -8 0 nan\nWalker -8 0 1e99\nFacing 9 9\nDance 5\nCharacter choose\nWalker -8 -0 150\r\n";
    ck("a level keeps only what it may say", safeLevel(level) == "Player 6.0 18.0 1.72 0.20 2427 4602\nProps ./mine.json\nAnimals Hare 8\nCharacter choose\nWalker -8 -0 150\n");
    RegionFile::replace(packed, { { { "LEVL" }, text(level) } });
    ck("also when it is read from a region that somebody else has made", !levelOf(RegionFile(packed))->contains("passwd"));

    // The tool
    const auto tool = [&](const string& words) { return system(("python3 '" + string(arguments[1]) + "/tools/region.py' " + words + " > /dev/null 2>&1").c_str()) == 0; };
    const string one = "'" + file.string() + "'", taken = (here / "taken").string();
    ck("the tool finds all parts whole", tool("check " + one));
    ck("and unpacks them the same", tool("get " + one + " HGHT 1 2 '" + taken + "'") && whole(taken) == hills);
    ofstream(here / "level.txt") << "Facing 40\n";
    ck("the game reads what the tool has changed", tool("set-level " + one + " '" + (here / "level.txt").string() + "'") && RegionFile(file).readText({ "LEVL" }, 100) == "Facing 40\n");
    RegionFile(file).check();
    put(torn, wrong);
    ck("the tool notices damage as well", !tool("check '" + torn.string() + "'"));

    fs::remove_all(here);
    printf("%d failures\n", bad);
    return bad != 0;
}
