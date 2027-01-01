/**
 * @file RegionRules.cpp
 * @brief Region files: what goes in comes out, changes are safe, and files that are damaged or mean harm do none.
 *
 * The argument is the folder of the repository, for tools/region.py, which reads and writes the same files.
 */

#include "environment/LandmarkShelf.h"
#include "environment/Landmarks.h"
#include "environment/RegionFile.h"
#include "environment/RegionInfo.h"
#include "environment/TerrainManifest.h"
#include "ui/LandPicture.h"
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <iostream>
#include <limits>
#include <random>
#include <set>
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
    fs::create_directories(here);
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

    // Land
    const string bounds = R"("name":"Hills","worldOriginLatLon":[64.2,-22.1],"tileBoundsUpperLeft":{"row":4,"col":0},"tileBoundsLowerRight":{"row":4,"col":1},"channels":["height","water"])";
    const string ribbons = R"("ribbons":[{"paved":true,"points":[[1,2,3,4,0],[9,2,3,4,0]]}])";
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
    const TerrainManifest land = TerrainManifest::loadFromFile(packed);
    ck("the game finds its tiles, and knows which are missing", land.name == "Hills" && land.tileBoundsLowerRight.row == 4 && land.readTile(TerrainChannel::HEIGHT, { 4, 1 }) == hills
           && land.readTile(TerrainChannel::WATER, { 4, 1 }) == hills && land.readTile(TerrainChannel::WATER, { 4, 0 }).empty() && land.readTile(TerrainChannel::COVER, { 4, 0 }).empty()
           && land.readHeights(TerrainChannel::HEIGHT, { 9, 9 }).empty());
    ck("and its roads", land.ribbons().contains("[1,2,3,4,0]"));
    const RegionInfo known = RegionInfo::of(*land.region);
    ck("a region knows what it is", known.title == title && known.name == "Hills" && known.rows == 1 && known.cols == 2 && known.author.empty() && known.credits == vector<string>{ "Somebody" });
    const RegionPicture picture = RegionPicture::of(*land.region);
    ck("and has a picture", picture.width == 2 && picture.height == 1 && picture.pixels == Bytes(6, 9));
    ck("it need not have a level", !levelOf(*land.region));

    // The picture of it on a map. The first tile has no water, and that of the second reaches up to the ground
    MapColours colours;
    colours.cover.fill({ 0.5f, 0.6f, 0.4f, 1.0f });
    colours.parts[MapColours::Water] = { 0.2f, 0.4f, 1.0f, 1.0f };
    atomic<float> done = 0.0f;
    atomic<bool>  isStopped = false;
    const LandPicture painted = paintLand(land, colours, 128, done, isStopped);
    const auto pixel = [&](int x, int y) { const uint8_t* p = &painted.pixels[4 * (y * painted.width + x)]; return glm::ivec4(p[0], p[1], p[2], p[3]); };
    ck("it can be painted, as large as asked for", painted.width == 128 && painted.height == 64 && painted.metresPerPixel == 16.0f && painted.pixels.size() == 4 * 128 * 64 && done == 1.0f);
    ck("with land in the west and water in the east", pixel(63, 30).g > pixel(63, 30).b && pixel(64, 30) == glm::ivec4(51, 102, 255, 255) && pixel(127, 63) == pixel(64, 30));
    set<int> shades;
    for (int y = 0; y < 64; y++) shades.insert(pixel(30, y).g);
    ck("and light on its hills", shades.size() > 3 && *shades.begin() >= 110 && *shades.rbegin() <= 172);
    ck("a large picture is no finer than the land is", paintLand(land, colours, 9999, done, isStopped).width == 512);
    isStopped = true;
    ck("and it can be given up", paintLand(land, colours, 128, done, isStopped).pixels.empty());

    // Landmarks
    ck("it need not have landmarks", landmarksOf(*land.region).empty());
    const auto listing = [&](const string& list)
    {
        RegionFile::replace(packed, { { { "LMRK" }, text(list) } });
        return landmarksOf(RegionFile(packed));
    };
    const string church = R"({"id":"way/12","name":"St. Mary","kind":"building","at":[1500,700.5],"latLon":[64.19,-22.05],"turned":30,"wikidata":"Q1","tags":{"height":"31"},"outline":[[-20,-10],[20,-10],[20,10],[-20,10]]})";
    const string light  = R"({"id":"node/3","name":"Ljós\n","english":"Light","kind":"lighthouse","at":[10,20],"turned":0})";
    const string bridge = R"({"id":"relation/4","name":"Bridge","kind":"something new","at":[900,20],"turned":-5,"line":[[-50,0],[50,0]]})";
    const vector<Landmark> marks = listing("{\"landmarks\":[" + church + "," + light + "," + bridge + "]}");
    ck("it says what its landmarks are, in their order", marks.size() == 3 && marks[0].name == "St. Mary" && marks[0].kind == Landmark::Kind::Building && marks[0].wikidata == "Q1" && marks[0].isClosed && marks[0].shape.size() == 4 && marks[0].tags == map<string, string>{ { "height", "31" } }
           && marks[1].name == "Ljós" && marks[1].english == "Light" && marks[1].kind == Landmark::Kind::Lighthouse && marks[1].shape.empty() && marks[1].wikidata.empty()
           && marks[2].kind == Landmark::Kind::Other && !marks[2].isClosed && marks[2].shape.size() == 2);
    const glm::vec2 end = marks[0].inWorld({ 20.0f, 0.0f });
    ck("turned to the left, its east end lies further north", abs(end.x - (1500.0f + 17.32f)) < 0.01f && abs(end.y - (700.5f - 10.0f)) < 0.01f);
    const auto isLeftOut = [&](const string& from, const string& to)
    {
        string other = church;
        other.replace(other.find(from), from.size(), to);
        return listing("{\"landmarks\":[" + other + "," + light + "]}").size() == 1;
    };
    ck("one that makes no sense is left out, and the others stay", isLeftOut("way/12", "../../etc") && isLeftOut("way/12", "way/") && isLeftOut("St. Mary", "") && isLeftOut("1500", "2500") && isLeftOut("1500", "-1") && isLeftOut("1500", "1e99")
           && isLeftOut(":30", ":1e9") && isLeftOut("[-20,-10]", "[-20]") && isLeftOut("[-20,-10]", "[-2e5,0]") && isLeftOut("[[-20,-10],[20,-10],", "[") && isLeftOut("\"building\"", "7") && isLeftOut("way/12", "node/3") && !isLeftOut("Q1", "x"));
    string many;
    for (int i = 0; i < 3000; i++) many += (i ? "," : "") + string(R"({"id":"way/)") + to_string(i) + R"(","name":"A","kind":"building","at":[1,1]})";
    ck("nor can there be endless ones, or none at all", listing("{\"landmarks\":[" + many + "]}").size() == 2000 && listing("{\"landmarks\":7}").empty() && listing("[").empty() && listing("{}").empty() && listing("").empty());

    string tags;
    for (int i = 0; i < 300; i++) tags += (i ? ",\"" : "\"") + to_string(i) + "\":\"x\"";
    string tagged = church;
    tagged.replace(tagged.find(R"("height":"31")"), 13, R"("odd":7,)" + tags);
    const auto many_tags = listing("{\"landmarks\":[" + tagged + "]}");
    ck("nor endless facts about one", many_tags.size() == 1 && many_tags[0].tags.size() == 40 && !many_tags[0].tags.contains("odd"));
    put(here / "models.json", text(R"({"way/12":"Church","nonsense":"X","way/13":7})"));
    put(here / "broken.json", text("{"));
    ck("the game knows which have a model", loadLandmarkModels((here / "models.json").string()) == map<string, string>{ { "way/12", "Church" } });
    ck("and a list that can't be read has none", loadLandmarkModels((here / "broken.json").string()).empty() && loadLandmarkModels((here / "none.json").string()).empty());
    ck("its own list is fine", loadLandmarkModels(string(arguments[1]) + "/bin/landmarks.json").size() == 5);

    // The shelf with those that were made
    LandmarkShelf shelf(here / "shelf");
    const auto made = [&](const char* name, const string& what) { fs::create_directories(here / "shelf" / name); put(here / "shelf" / name / "model.glb", text(what)); };
    ck("a shelf that isn't there is empty", shelf.all().empty() && !shelf.hasBefore("way/12") && !shelf.putAway("way/12"));
    made("way-12", "one"), made("way-x", "odd"), made(".way-13.new", "half"), fs::create_directories(here / "shelf/way-14");
    ck("it knows what is whole", shelf.all().size() == 1 && shelf.all().begin()->first == "way/12");
    ck("one can be put away", shelf.putAway("way/12") && shelf.all().empty() && shelf.hasBefore("way/12"));
    ck("and brought back", shelf.bringBack("way/12") && shelf.all().size() == 1 && !shelf.hasBefore("way/12"));
    shelf.putAway("way/12"), made("way-12", "two");
    ck("or change places with the one that came after", shelf.bringBack("way/12") && whole(here / "shelf/way-12/model.glb") == text("one") && shelf.bringBack("way/12") && whole(here / "shelf/way-12/model.glb") == text("two"));
    ck("nothing else can be named", !shelf.putAway("../a") && !shelf.bringBack("way/../../a") && !shelf.hasBefore(""));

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
