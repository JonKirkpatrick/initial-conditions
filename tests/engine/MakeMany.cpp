/**
 * @file MakeMany.cpp
 * @brief Making many landmarks from the map: looking for photos, choosing, making them one at a time, and going on after a stop.
 *
 * fake_batch_agent.py stands in for the agent. REGION=file.region takes pictures of what is known about a real region instead, and starts nothing.
 */

#include "Harness.h"
#include "environment/RegionFile.h"
#include "scenes/Scene_Landmarks.h"
#include "scenes/Scene_Menu.h"
#include <filesystem>
#include <format>
#include <fstream>

const sf::Vector2u testWindow{1920, 1080};
namespace fs = std::filesystem;

int main(int, char** arguments)
{
    const fs::path root = arguments[1], mine = fs::absolute("make_many");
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
    const auto open = [&](const std::string& region)
    {
        Location place;
        place.title = fs::path(region).stem().string(), place.land = region;
        auto map = std::make_shared<Scene_Landmarks>(g, place, menu->m_landmarkBuilder, menu->m_landmarkQueue, menu->m_library);
        g.changeScene("LANDMARKS", map, false, true);
        g.run(2);
        return map;
    };
    const std::string program = (root / "tools/landmarks/batch.py").string();

    if (const char* other = getenv("REGION"))
    {
        menu->m_landmarkQueue = std::make_shared<LandmarkQueue>("landmark_maker.json", program, LandmarkShelf(root / "bin/landmarks"));
        auto map = open(other);
        until([&] { return !map->m_painting.valid() && !map->m_queue->m_known.empty(); }, 60);
        g.act(InputAction::SwitchView), g.run(3), g.snap("make_many_real");
        for (int i = 0; i < 8; ++i) map->step(1);
        g.run(3), g.snap("make_many_real_chosen");
        map->goOn(), g.run(3), g.snap("make_many_real_sure");
        return 0;
    }
    if (std::system("command -v blender > /dev/null") != 0)
    {
        printf("PASS  left out, as there is no Blender here\n");
        return 0;
    }

    fs::remove_all(mine);
    fs::create_directories(mine / "own/photos");
    for (const char* name : {"01.jpg", "02.jpg"}) (void)sf::Image({640, 480}, sf::Color(150, 170, 200)).saveToFile(mine / "own/photos" / name);
    std::ofstream(mine / "own/photos.json") << R"([{"file":"01.jpg","title":"Front","about":""},{"file":"02.jpg","title":"Side","about":""}])";
    std::ofstream(mine / "maker.json") << "{\"command\": \"" << (root / "tests/helpers/fake_batch_agent.py").string() << "\", \"photos_in\": \"" << (mine / "own").string() << "\", \"minutes\": 3}";
    setenv("FAKE_AGENT", mine.c_str(), 1);
    const auto chapel = [](int id, const char* name, const char* kind = "building")
    {
        return std::format(R"({{"id":"way/{}","name":"{}","kind":"{}","at":[{},7202],"latLon":[47.567,-52.71],"turned":30,"tags":{{"building":"chapel"}},"outline":[[-6,-15],[6,-15],[6,11],[2.6,11],[2.6,15],[-2.6,15],[-2.6,11],[-6,11]]}})", 990000200 + id, name, kind, 11500 + 100 * id);
    };
    const std::string marks = "{\"landmarks\":[" + chapel(1, "First Chapel") + "," + chapel(2, "A Bridge", "bridge") + "," + chapel(3, "Dark Chapel") + "," + chapel(4, "Mumbling Chapel") + "," + chapel(5, "Breaking Chapel") + "," + chapel(6, "Last Chapel") + "]}";
    const std::string region = (mine / "Many.region").string();
    fs::copy_file("StJohns.region", region);
    RegionFile::replace(region, {{{"LMRK"}, {marks.begin(), marks.end()}}});

    menu->m_landmarkBuilder = std::make_shared<LandmarkBuilder>((mine / "maker.json").string(), (root / "tools/landmarks/maker.py").string(), LandmarkShelf(mine / "shelf"));
    menu->m_landmarkQueue   = std::make_shared<LandmarkQueue>((mine / "maker.json").string(), program, LandmarkShelf(mine / "shelf"), (mine / "work").string());
    LandmarkQueue& queue = *menu->m_landmarkQueue;
    const auto state = [&](int id) { const auto* one = queue.known("way/" + std::to_string(990000200 + id)); return one ? one->state : std::string("nothing"); };
    const auto isOnShelf = [&](int id) { return fs::exists(mine / "shelf" / ("way-" + std::to_string(990000200 + id)) / "model.glb"); };
    const auto isIdle = [&] { return !queue.isWorking() && !queue.m_child.isRunning(); };

    // Which can be made
    auto map = open(region);
    ck("it opens with one at a time", !map->m_isMany);
    ck("what can't be made is known at once, without the agent", until([&] { return state(2) == "out"; }, 20) && queue.unchecked() == 5 && !fs::exists(mine / "calls"));
    g.act(InputAction::SwitchView);
    g.run(3), g.snap("make_many_start");
    ck("nothing is ticked before photos were found", map->m_isMany && map->ticked().empty());
    g.act(InputAction::Action);
    ck("the button looks for photos", queue.isWorking() && !queue.isMaking());
    ck("and no single one can be made meanwhile", !map->canMake(map->m_landmarks[0]));
    g.run(3), g.snap("make_many_finding");
    ck("the verdicts come in", until(isIdle, 60) && queue.trouble().empty() && state(1) == "good" && state(3) == "poor" && state(4) == "fair" && state(6) == "good");
    ck("good and fair ones are ticked", map->ticked().size() == 4);

    // Choosing
    for (int i = 0; i < 4; ++i) g.act(InputAction::Down);
    g.act(InputAction::Interact);
    ck("one can be left out", map->ticked().size() == 3 && until(isIdle, 20) && state(4) == "skipped");
    g.run(3), g.snap("make_many_chosen");
    map->m_most = 99;
    g.run(2);
    ck("no more than there are", map->m_most == 3);
    g.act(InputAction::MoveLeft);
    g.act(InputAction::Action);
    ck("it asks first", map->m_isSure && !queue.isWorking());
    g.run(3), g.snap("make_many_sure");

    // Making them, with a stop in between
    g.act(InputAction::Action);
    ck("then it starts with the first two", queue.isMaking() && queue.m_jobs.size() + queue.m_child.isRunning() == 1);
    until([&] { return queue.number() == 1; }, 20);
    g.run(3), g.snap("make_many_making");
    queue.stop();
    ck("it can be stopped, and what was known stays", until(isIdle, 20) && !queue.isWorking() && map->ticked().size() == 3 && queue.trouble().empty());
    map->m_most = 2, map->m_isSure = true, map->goOn();
    map.reset();
    g.act(InputAction::Quit);
    g.run(3);
    ck("it goes on in the menu", g.currentScene() == menu && queue.isMaking());
    until([&] { return queue.number() == 1; }, 20), g.run(2), g.snap("make_many_menu");

    // Nobody listens while somebody plays
    sf::sleep(sf::seconds(12));
    ck("and while nobody listens", isOnShelf(1));
    ck("the one that can't be done is said to have failed, and the next isn't made", until(isIdle, 60) && state(5) == "failed" && !isOnShelf(6) && queue.result().starts_with("Made 1 of 2"));
    map = open(region);
    until(isIdle, 20);
    g.act(InputAction::SwitchView), map->step(1), g.run(3), g.snap("make_many_done");
    ck("the map knows the new one", map->isMade(map->m_landmarks[0]) && map->ticked().size() == 1);

    // The allowance runs out
    std::ofstream(mine / "empty") << "";
    map->m_isSure = true, map->goOn();
    ck("without an allowance it waits, and says so", until([&] { return queue.paused().contains("limit"); }, 30) && queue.isWorking());
    g.run(3), g.snap("make_many_paused");
    queue.stop(), until(isIdle, 20);
    ck("nobody is blamed for that", state(6) == "good");
    ck("no OpenGL errors", glErrs == 0);
    fs::remove_all(mine);
    printf("%d failures\n", failures);
    return failures != 0;
}
