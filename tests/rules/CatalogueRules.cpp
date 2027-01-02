/**
 * @file CatalogueRules.cpp
 * @brief Reading the list of shared landmarks, which may hold anything, finding something in it, the shelf that they go to, and sharing one.
 */

#include "environment/Catalogue.h"
#include "environment/LandmarkLetter.h"
#include "environment/LandmarkShelf.h"
#include "environment/Landmarks.h"
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <nlohmann/json.hpp>
#include <unistd.h>
#include <zlib.h>
using namespace std;
using nlohmann::json;
namespace fs = std::filesystem;

int bad = 0;
void ck(const char* name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    bad += !ok;
}

json entry(const string& id, const string& title, const json& page = nullptr)
{
    json files;
    for (const char* name : SharedAsset::FILES) files[name] = { { "bytes", 10 }, { "sha256", string(64, 'a') } };
    return { { "id", "way-" + id }, { "kind", "landmark" }, { "version", 1 }, { "title", title }, { "description", "Red brick" }, { "where", "Victoria, British Columbia" }, { "tags", { "hotel" } }, { "maker", "someone" },
             { "licence", "CC-BY-4.0" }, { "size", { { "width", 10 }, { "depth", 20 }, { "height", 30 } } }, { "place", { { "osm", "way/" + id }, { "wikidata", page } } }, { "path", "landmarks/way-" + id }, { "files", files } };
}
Catalogue listOf(const vector<json>& assets, int format = 1) { return Catalogue::of(json{ { "format", format }, { "files_at", "https://raw.githubusercontent.com/a/b/c" }, { "assets", assets } }.dump()); }
bool refuses(const function<void()>& what)
{
    try { what(); }
    catch (const runtime_error&) { return true; }
    return false;
}
string zipOf(const string& name, const string& content, int packing = 0, unsigned claims = 0)
{
    const auto number = [](unsigned v, int n) { string s; while (n--) s += char(v & 255), v >>= 8; return s; };
    const unsigned size = claims ? claims : unsigned(content.size());
    return number(0x04034b50, 4) + number(20, 2) + number(0, 2) + number(packing, 2) + number(0, 8) + number(size, 4) + number(size, 4) + number(unsigned(name.size()), 2) + number(0, 2) + name + content;
}

/// What is packed in a letter, as tools/share.py of initial-conditions-assets reads it.
json unpacked(const string& letter)
{
    const size_t from = letter.find("```landmark\n") + 12;
    string bytes, out(600000, 0);
    unsigned held = 0;
    int bits = 0;
    for (const char c : letter.substr(from, letter.find("\n```", from) - from))
    {
        held = held << 6 | unsigned(string("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_").find(c));
        if ((bits += 6) >= 8) bytes += char(held >> (bits -= 8) & 255);
    }
    uLongf size = out.size();
    if (uncompress(reinterpret_cast<Bytef*>(out.data()), &size, reinterpret_cast<const Bytef*>(bytes.data()), bytes.size()) != Z_OK) return {};
    return json::parse(out.substr(0, size));
}

int main()
{
    // Searching
    json empress = entry("1", "The Empress", "Q7"), tower = entry("2", "Tower of Trials"), inn = entry("3", "An Inn");
    empress["also"] = { { { "name", "Château Victoria" } } };
    tower["tags"] = { "tower", "historic" };
    inn["description"] = "Next to the Empress";
    const Catalogue c = listOf({ inn, tower, empress });
    const auto titles = [&](const string& words, const string& tag = "") { string s; for (size_t i : c.search(words, tag)) s += c.all()[i].title + "|"; return s; };
    ck("no words find all, by title", titles("") == "An Inn|The Empress|Tower of Trials|");
    ck("the title counts more than the description", titles("empress") == "The Empress|An Inn|");
    ck("accents and case don't matter", titles("CHATEAU") == "The Empress|" && titles("châTEAU") == "The Empress|" && plainText("ÉŁódź Ñandú") == "elodz nandu");
    ck("every word has to be there", titles("victoria trials") == "Tower of Trials|" && titles("victoria nothing").empty());
    ck("a tag narrows it", titles("", "historic") == "Tower of Trials|" && titles("empress", "tower").empty());
    ck("the tags in use", c.tags() == vector<string>{ "historic", "hotel", "tower" });
    ck("files are beside the address", c.filesAt() == "https://raw.githubusercontent.com/a/b/c/" && c.all()[0].folderName() == "way-3");
    Landmark one;
    one.id = "way/2";
    ck("a landmark is found by its id", c.find(one) && c.find(one)->title == "Tower of Trials");
    one.id = "relation/99", one.wikidata = "Q7";
    ck("or by its page in Wikidata", c.find(one) && c.find(one)->title == "The Empress");
    one.wikidata.clear();
    ck("but not if it has neither", c.find(one) == nullptr);

    json wordy = entry("4", "Wordy");
    wordy["description"] = string(400, 'x');
    ck("a long description is all there", listOf({ wordy }).all()[0].description.size() == 400);
    wordy["description"] = string(5000, 'x');
    ck("but not one without end", listOf({ wordy }).all()[0].description.size() == 1600);

    // What makes no sense
    const auto without = [&](const char* what, const function<void(json&)>& spoil)
    {
        json spoiled = entry("5", "Spoiled");
        spoil(spoiled);
        const Catalogue list = listOf({ spoiled, tower });
        ck(what, list.all().size() == 1 && list.all()[0].title == "Tower of Trials");
    };
    without("a path that leads elsewhere is left out", [](json& j) { j["path"] = "landmarks/../../x"; });
    without("so is an id that does", [](json& j) { j["place"]["osm"] = "way/../5"; });
    without("so is a hash that is none", [](json& j) { j["files"]["model.glb"]["sha256"] = "$(reboot)"; });
    without("so is a huge file", [](json& j) { j["files"]["model.glb"]["bytes"] = 4000000000u; });
    without("so is one without its model", [](json& j) { j["files"].erase("model.glb"); });
    without("so is one without a title", [](json& j) { j["title"] = " \n"; });
    without("so is a number for a text", [](json& j) { j["where"] = 5; });
    without("so is one that is listed twice", [](json& j) { j = entry("2", "Tower again"); j["version"] = 0; });
    without("another kind of asset waits for a newer game", [](json& j) { j["kind"] = "animal"; });
    json twice = entry("2", "Second");
    ck("the first of two with one id counts", listOf({ tower, twice }).all().size() == 1);
    ck("a newer format is refused", refuses([&] { listOf({ tower }, 2); }));
    ck("so is what is no list", refuses([] { Catalogue::of("[]"); }) && refuses([] { Catalogue::of("{\"format\":1,\"assets\":{}}"); }) && refuses([] { Catalogue::of(""); }));

    // Pictures
    const string zip = zipOf("a.jpg", "first") + zipOf("b.jpg", "second") + "PK\x01\x02 and so on";
    const auto files = filesInZip(zip);
    ck("files come out of a zip", files.size() == 2 && files.at("a.jpg") == "first" && files.at("b.jpg") == "second");
    ck("but not if it is packed, cut off or lies", filesInZip(zipOf("a", "x", 8)).empty() && filesInZip(zip.substr(0, 33)).empty() && filesInZip(zipOf("a", "x", 0, 4000000000u)).empty() && filesInZip("").empty());

    // The shelf
    const fs::path place = fs::temp_directory_path() / ("catalogue_rules_" + to_string(getpid()));
    const auto make = [&](const fs::path& folder, const string& model, int version)
    {
        fs::create_directories(folder);
        ofstream(folder / "model.glb") << model;
        if (version > 0) ofstream(folder / "asset.json") << "{\"version\":" << version << "}";
        return folder;
    };
    const auto model = [&] { ifstream file(place / "shelf/way-1/model.glb"); string s; file >> s; return s; };
    LandmarkShelf shelf(place / "shelf");
    const string id = "way/1";
    const fs::path first = make(place / "first", "first", 1), second = make(place / "second", "second", 2);
    ck("one from the catalogue gets there", shelf.take(id, first) && model() == "first" && shelf.sharedVersion(id) == 1 && shelf.all().size() == 1);
    ck("a newer one takes its place", shelf.take(id, second) && model() == "second" && shelf.sharedVersion(id) == 2 && shelf.hasBefore(id));
    fs::remove_all(place / "shelf");
    make(place / "shelf/way-1", "mine", 0);
    ck("the player's own is not from there", shelf.sharedVersion(id) == 0);
    shelf.take(id, first), shelf.take(id, second);
    ck("two versions later, the player's own is still there", model() == "second" && shelf.bringBack(id) && model() == "mine");
    shelf.bringBack(id);
    ck("also if the shared one is put away", model() == "second" && shelf.putAway(id) && shelf.all().empty() && shelf.bringBack(id) && model() == "mine");
    ck("no other names", !shelf.take("../x", first) && !shelf.take("way/1/2", first) && shelf.sharedVersion("../first") == 0);
    ck("what isn't there leaves all as it was", !shelf.take(id, place / "nowhere") && model() == "mine");

    // Sharing one
    const fs::path mine = make(place / "mine", "mine", 0);
    const auto put = [&](const char* name, const string& text) { ofstream(mine / name) << text; };
    put("recipe.json", R"({"zebra":1,"apple":[0.1,-2.5]})"), put("landmark.json", R"({"osm":"way/1","title":"siʔem"})");
    put("photos.json", R"([{"title":"A.jpg","by":"Ann Lee ann@example.com","licence":"CC0","chosen":true,"page":"x"},{"title":"B.jpg","by":"Bob","licence":"CC0","chosen":false}])");
    LandmarkWords words{ .title = "City Hall & more", .also = "siʔem", .description = "Red", .where = "Victoria", .style = "", .tags = { "civic" } };
    const string letter = letterAbout(mine, words);
    const json   data   = unpacked(letter);
    ck("a letter holds all that is needed", data["format"] == 1 && data["recipe"]["apple"][1] == -2.5 && data["landmark"]["title"] == "siʔem" && data["also"] == json{ "siʔem" } && data["tags"] == json{ "civic" } && data["style"] == "");
    ck("with the photos that were used, and nobody's address", data["photos"].size() == 1 && data["photos"][0] == json{ "A.jpg", "Ann Lee", "CC0" } && letter.find("example") == string::npos);
    ck("and says under which licence", letter.find("CC BY-SA 4.0") != string::npos);
    const string link = linkTo("https://github.com/a/b/issues/new", "Share City Hall & more", letter);
    ck("a link has no odd letters", link.starts_with("https://github.com/a/b/issues/new?title=Share%20City%20Hall%20%26%20more&body=") && link.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_.~%?&=:/") == string::npos);
    ck("words are checked first", words.problem().empty());
    const auto wrong = [&](const function<void(LandmarkWords&)>& spoil) { LandmarkWords w = words; spoil(w); return !w.problem().empty(); };
    ck("none may be missing", wrong([](auto& w) { w.title = " "; }) && wrong([](auto& w) { w.where.clear(); }) && wrong([](auto& w) { w.description.clear(); }) && wrong([](auto& w) { w.tags.clear(); }));
    ck("nor too long, in letters", wrong([](auto& w) { w.description = string(401, 'x'); }) && wrong([](auto& w) { w.tags = vector<string>(9, "a"); }) && !wrong([](auto& w) { w.style.clear(); for (int i = 0; i < 60; ++i) w.style += "ʔ"; }));
    put("photos.json", "[]");
    ck("without photos it can't be shared", refuses([&] { letterAbout(mine, words); }));
    fs::remove(mine / "recipe.json");
    ck("nor without its recipe", refuses([&] { letterAbout(mine, words); }));
    const Catalogue kinds = Catalogue::of(json{ { "format", 1 }, { "files_at", "https://raw.githubusercontent.com/a" }, { "assets", json::array() }, { "tags", { { "tower", "Has one" }, { "odd", 5 } } } }.dump());
    ck("the list says which kinds there are", kinds.kinds().size() == 1 && kinds.kinds().at("tower") == "Has one" && c.kinds().size() == 3);
    fs::remove_all(place);
    printf("%d failures\n", bad);
    return bad != 0;
}
