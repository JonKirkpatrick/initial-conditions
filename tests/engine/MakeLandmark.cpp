/**
 * @file MakeLandmark.cpp
 * @brief Having landmarks made from the map, and finding them in the world. The real maker and the real checks, with a stand-in for the agent and photos from a folder.
 *
 * It needs Blender and Pillow. Its argument is the folder of the repository.
 * SHELF=folder takes pictures of the landmarks in that folder instead, where they stand in St. John's.
 */

#include "Harness.h"
#include "scenes/Scene_Landmarks.h"
#include "scenes/Scene_Menu.h"
#include <filesystem>
#include <format>
#include <fstream>

const sf::Vector2u testWindow{1920, 1080};
namespace fs = std::filesystem;

int main(int, char** arguments)
{
    if (const char* other = getenv("SHELF"))
    {
        TestGame g;
        auto& made = *g.camp->m_madeLandmarks;
        made.m_shelf = LandmarkShelf(other);
        made.refresh();
        g.camp->m_select.reset();
        g.camp->m_curtain = 0;
        g.camp->m_gameTimeOfDay = 14;
        if (g.camp->m_played->m_playsCharacter) g.camp->leaveCharacter();
        auto& player = g.camp->m_entityManager.getTransform(g.camp->m_player);
        for (const Landmark& one : made.m_landmarks)
            if (made.m_standing.contains(one.id))
                for (const glm::vec2 way : {glm::vec2(.8f, .6f), glm::vec2(-.8f, .6f), glm::vec2(.6f, -.8f), glm::vec2(-.6f, -.8f)})
                {
                    const glm::vec2 at = one.at + way * 62.f;
                    sf::Clock clock;
                    while (clock.getElapsedTime().asSeconds() < 2.5f) player.pos = {at.x, g.camp->heightAt(one.at.x, one.at.y) + 22, at.y}, player.setOrientation(Heading::facing(-way) * glm::angleAxis(-.2f, glm::vec3(1, 0, 0))), g.run(1);
                    static int count = 0;
                    g.snap("made_" + std::to_string(count++));
                }
        return 0;
    }
    const fs::path root = arguments[1], mine = fs::absolute("make_landmark");
    if (std::system("command -v blender > /dev/null") != 0)
    {
        printf("PASS  left out, as there is no Blender here\n");
        return 0;
    }
    fs::remove_all(mine);
    fs::create_directories(mine / "own/photos");
    for (const char* name : {"01.jpg", "02.jpg"}) (void)sf::Image({640, 480}, sf::Color(150, 170, 200)).saveToFile(mine / "own/photos" / name);
    std::ofstream(mine / "own/photos.json") << R"([{"file":"01.jpg","title":"Front","about":"","taken":"2020","from":[0,60]},{"file":"02.jpg","title":"Side","about":"","taken":""}])";
    std::ofstream(mine / "maker.json") << "{\"command\": \"" << (root / "tests/helpers/fake_landmarker.py").string() << "\", \"photos_in\": \"" << (mine / "own").string() << "\", \"minutes\": 3}";

    // The chapel of the example, on dry land in the town, and others that go wrong
    const auto chapel = [](int id, const char* name, float x, const char* more = "")
    {
        return std::format(R"({{"id":"way/{}","name":"{}","kind":"building","at":[{},7202],"latLon":[47.567,-52.71],"turned":30,"tags":{{"building":"chapel"}}{},"outline":[[-6,-15],[6,-15],[6,11],[2.6,11],[2.6,15],[-2.6,15],[-2.6,11],[-6,11]]}})", 990000000 + id, name, x, more);
    };
    const std::string list = "{\"landmarks\":[" + chapel(1, "Testing Chapel", 11549) + "," + chapel(2, "Chapel that stops late", 11700) + "," + chapel(3, "Chapel that gives up", 11800) + "," + chapel(4, "A Bridge", 11900) + "]}";
    std::string marks = list;
    marks.replace(marks.rfind("\"building\",\"at\""), 10, "\"bridge\"");
    const std::string region = (mine / "Town.region").string();
    fs::copy_file("StJohns.region", region);
    RegionFile::replace(region, {{{"LMRK"}, {marks.begin(), marks.end()}}});

    TestGame g;
    g.camp.reset();
    const auto until = [&](auto ready, float most)
    {
        sf::Clock clock;
        while (!ready() && clock.getElapsedTime().asSeconds() < most) g.run(1);
        return ready();
    };
    g.act(InputAction::Quit);
    g.run(2);
    auto menu = std::dynamic_pointer_cast<Scene_Menu>(g.currentScene());
    menu->m_landmarkBuilder = std::make_shared<LandmarkBuilder>((mine / "maker.json").string(), (root / "tools/landmarks/maker.py").string(), LandmarkShelf(mine / "shelf"));
    LandmarkBuilder& builder = *menu->m_landmarkBuilder;
    Location town;
    town.title = "Town", town.land = region;
    const auto open = [&]
    {
        auto map = std::make_shared<Scene_Landmarks>(g, town, menu->m_landmarkBuilder, menu->m_landmarkQueue, menu->m_library);
        g.changeScene("LANDMARKS", map, false, true);
        g.run(2);
        return map;
    };

    // A game goes on there meanwhile
    const auto play = [&]
    {
        g.camp = std::make_shared<Scene_IC_Camp>(g, region);
        g.changeScene("CAMP", g.camp, false, true);
        g.camp->m_madeLandmarks->m_shelf = LandmarkShelf(mine / "shelf");
        g.camp->m_madeLandmarks->refresh();
        g.camp->m_entityManager.getTransform(g.camp->m_player).pos = {11549, 60, 7260};
        g.wait(2);
    };
    const auto standing = [&]
    {
        int count = 0;
        for (const auto& group : g.camp->m_placedProps->groups())
            for (const ModelInstance& one : group.placed) count += std::abs(one.positionAndScale.x - 11549) < .1f && std::abs(one.positionAndScale.z - 7202) < .1f;
        return count;
    };
    const auto isSolid = [&]
    {
        bool touches = false;
        g.camp->m_collision.forEachPropContact({11549, g.camp->heightAt(11549, 7202) + 1, 7202}, .4f, [&](auto&&...) { touches = true; });
        return touches;
    };
    play();
    ck("nothing stands there yet", standing() == 0 && !isSolid());

    auto map = open();
    map->step(1);
    g.run(3);
    ck("one can be made, and a bridge can't", map->m_landmarks.size() == 4 && map->canMake(map->m_landmarks[0]) && !map->canMake(map->m_landmarks[3]));
    g.snap("make_landmark_button");
    g.act(InputAction::Action);
    ck("the button starts it", builder.isBusy() && builder.trouble().empty());
    g.wait(1);
    g.snap("make_landmark_busy");
    ck("only one at a time", !map->canMake(map->m_landmarks[1]) && !builder.start(region, map->m_landmarks[1]));
    map.reset();
    g.act(InputAction::Quit);
    g.run(2);
    ck("it goes on in the menu", g.currentScene() == menu && builder.isBusy());
    g.snap("make_landmark_menu");
    sf::Clock clock;
    ck("and is made", until([&] { return !builder.isBusy(); }, 120) && builder.isKept() && builder.trouble().empty());
    printf("  after %.0f s. %s\n", clock.getElapsedTime().asSeconds(), builder.trouble().c_str());
    const fs::path place = mine / "shelf/way-990000001";
    ck("the shelf has all of it", fs::exists(place / "model.glb") && fs::exists(place / "picture.png") && fs::exists(place / "recipe.json") && fs::exists(place / "photos.json") && !builder.shelf().hasBefore("way/990000001"));

    map = open();
    map->step(1);
    g.wait(1);
    ck("the map knows it, with a picture", map->isMade(map->m_landmarks[0]) && map->m_picture);
    g.snap("make_landmark_made");

    // In the world
    g.changeScene("CAMP", nullptr, false, false);
    g.run(3);
    ck("it stands in the game that waited", standing() == 1 && isSolid());
    auto& player = g.camp->m_entityManager.getTransform(g.camp->m_player);
    g.camp->m_gameTimeOfDay = 13;
    g.camp->m_select.reset();
    g.camp->m_curtain = 0;
    if (g.camp->m_played->m_playsCharacter) g.camp->leaveCharacter();
    for (int i = 0; i < 90; ++i) player.pos = {11572, g.camp->heightAt(11549, 7202) + 9, 7242}, player.setOrientation(Heading::facing(glm::normalize(glm::vec2(-23, -40)))), g.run(1);
    g.snap("make_landmark_world");
    builder.shelf().putAway("way/990000001");
    g.act(InputAction::Quit);
    g.changeScene("CAMP", nullptr, false, false);
    g.run(3);
    ck("put away, it is gone, and nothing is in the way", standing() == 0 && !isSolid());
    builder.shelf().bringBack("way/990000001");
    play();
    ck("a new game has it from the start", standing() == 1 && isSolid());

    // What goes wrong
    map = open();
    map->step(1), map->step(1);
    map->make();
    ck("an agent that stops late leaves the one that passed", until([&] { return !builder.isBusy(); }, 120) && builder.isKept() && builder.trouble().empty() && map->isMade(map->m_landmarks[1]));
    map->step(1);
    map->make();
    ck("one that gives up makes none, and says so", until([&] { return !builder.isBusy(); }, 60) && !builder.isKept() && builder.trouble().contains("stopped") && !map->isMade(map->m_landmarks[2]));
    g.run(2), g.snap("make_landmark_trouble");
    map->make();
    g.wait(.5f);
    builder.stop();
    ck("it can be stopped", !builder.isBusy());
    std::ofstream(mine / "maker.json") << R"({"command": "/nowhere/claude"})";
    builder.start(region, map->m_landmarks[2]);
    ck("what is missing on this computer is said", until([&] { return !builder.isBusy(); }, 20) && builder.missing().size() == 1 && builder.missing()[0].what == "Claude Code");
    g.run(2), g.snap("make_landmark_missing");
    map->step(1);
    map->make();
    ck("a bridge stays as it is", !builder.isBusy());
    ck("no OpenGL errors", glErrs == 0);
    for (const char* name : {"way-990000001", "way-990000002", "way-990000003"}) fs::remove_all(root / "build/landmarks" / name);
    fs::remove(region);
    printf("%d failures\n", failures);
    return failures != 0;
}
