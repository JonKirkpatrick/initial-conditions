/**
 * @file NewLocation.cpp
 * @brief Picking a region on the map of the world, building it, finding it under New Game, and starting there.
 *
 * With a stand-in for Landfall, which the game "downloads" from a folder first. The argument is the folder of the repository.
 */

#include "Harness.h"
#include "scenes/Scene_Menu.h"
#include "scenes/Scene_NewLocation.h"
#include <filesystem>
#include <fstream>

const sf::Vector2u testWindow{1920, 1080};
namespace fs = std::filesystem;

int main(int, char** arguments)
{
    const fs::path root = arguments[1], mine = fs::absolute("new_location");
    fs::remove_all(mine);
    fs::create_directories(mine / "bin");
    std::ofstream(mine / "world.json")
        << R"({"steps":100,"land":[[[-2500,6300,1200,0,0,350,-1200,0],[-2000,6450,100,0,0,50,-100,0]]],"lakes":[],"places":[["Reykjavík","Iceland",64.15,-21.95,3],["London","United Kingdom",51.5,-0.12,0]]})";
    std::ofstream(mine / "landfall.json") << "{\"program\": \"" << (mine / "bin/landfall").string() << "\", \"download\": \"file://" << (mine / "shelf").string()
                                          << "\", \"map\": \"" << (mine / "world.json").string() << "\"}";

    // What can be downloaded: packed like the real one, for this system
    const auto offer = [&](const std::string& format, bool isDamaged = false)
    {
        const fs::path program = LandfallApp::programIn(mine / "pack");
        fs::remove_all(mine / "pack"), fs::remove_all(mine / "shelf");
        fs::create_directories(program.parent_path()), fs::create_directories(mine / "shelf");
        fs::copy_file(root / "tests/helpers/fake_landfall.py", program);
        fs::permissions(program, fs::perms::owner_all);
        std::ofstream(program.parent_path() / "format") << format;
        const std::string name = LandfallApp::archive(), top = program.lexically_relative(mine / "pack").begin()->string();
        const std::string pack = name.ends_with(".zip") ? "ditto -c -k --keepParent '" + (mine / "pack" / top).string() + "' " + name : "tar -cJf " + name + " -C '" + (mine / "pack").string() + "' " + top;
        const std::string sum  = "$(command -v sha256sum || echo shasum -a 256) " + name + " > " + name + ".sha256";
        ck("  (packed)", system(("cd '" + (mine / "shelf").string() + "' && " + pack + " && " + sum + (isDamaged ? " && echo x >> " + name : "")).c_str()) == 0);
    };

    TestGame g;
    const auto until = [&](auto ready, float most)
    {
        sf::Clock clock;
        while (!ready() && clock.getElapsedTime().asSeconds() < most) g.run(1);
        return ready();
    };
    const auto mouse = [&](glm::dvec2 at, const char* type) { g.currentScene()->doAction(Action(std::string(InputAction::LeftClick), type, sf::Vector2i(at.x, at.y))); };
    const auto move  = [&](glm::dvec2 at) { g.currentScene()->doAction(Action(std::string(InputAction::MouseMove), "START", sf::Vector2i(at.x, at.y))); };
    const auto drag  = [&](glm::dvec2 from, glm::dvec2 to) { move(from), mouse(from, "START"), move((from + to) / 2.0), move(to), mouse(to, "END"); g.run(2); };

    g.act(InputAction::Quit);
    g.run(2);
    auto menu = std::dynamic_pointer_cast<Scene_Menu>(g.currentScene());
    ck("in the menu again", menu != nullptr && menu->m_page == Scene_Menu::Page::Main);
    menu->m_locations.m_folder = mine / "locations";
    menu->m_builder = std::make_shared<LocationBuilder>(menu->m_locations, (mine / "landfall.json").string());
    LandfallApp& landfall = menu->m_builder->landfall();
    landfall.m_own = mine / "landfall", landfall.m_new = mine / "landfall.new";
    landfall.m_places.resize(1); // Whatever is installed on this computer stays out of it
    ck("nobody looks for Landfall before it is needed", landfall.state() == LandfallApp::State::Unknown);
    g.snap("location_menu");

    g.act(InputAction::Play);
    ck("New Game lists St. John's, and a way back", menu->m_items.size() == 2 && menu->m_items[0].label == "St. John's");
    g.act(InputAction::Back);
    ck("and back leads to the main menu", menu->m_page == Scene_Menu::Page::Main && menu->m_items.size() == 6);

    // The map
    g.act(InputAction::Down), g.act(InputAction::Down), g.act(InputAction::Play);
    g.run(3);
    auto map = std::dynamic_pointer_cast<Scene_NewLocation>(g.currentScene());
    ck("the third item opens the map", map != nullptr);
    if (!map) return 1;
    ck("the map is there without Landfall", map->m_missing.empty());
    const auto settled = [&] { return landfall.state() == LandfallApp::State::Missing || landfall.isReady(); };
    ck("which is missing", until(settled, 10) && !landfall.isReady() && landfall.trouble().empty());
    g.run(2);
    g.snap("location_world");

    // Getting Landfall
    const auto get = [&] { landfall.fetch(); return until(settled, 30); };
    ck("without the internet, the player reads so", get() && !landfall.isReady() && landfall.trouble().contains("online"));
    offer("1", true);
    ck("a damaged download is refused", get() && !landfall.isReady() && landfall.trouble().contains("damaged"));
    g.run(2);
    g.snap("location_damaged");
    offer("2");
    ck("and so is one for a newer game", get() && !landfall.isReady() && landfall.trouble().contains("newer"));
    ck("nothing is left of either", !fs::exists(landfall.m_own) && !fs::exists(landfall.m_new));
    offer("1");
    landfall.fetch();
    g.run(1);
    g.snap("location_getting");
    landfall.stop();
    ck("it can be stopped", landfall.state() == LandfallApp::State::Missing && !fs::exists(landfall.m_new));
    ck("and then it arrives", get() && landfall.isReady() && landfall.isOwn() && landfall.version() == "9.8.7" && landfall.trouble().empty() && !fs::exists(landfall.m_new));
    g.run(2);
    g.snap("location_ready");
    offer("2");
    ck("one that doesn't fit never replaces one that does", get() && landfall.isReady() && landfall.trouble().contains("newer") && fs::exists(landfall.program()));
    offer("1");
    ck("and a good one does", get() && landfall.isReady() && landfall.trouble().empty());
    landfall.m_state = LandfallApp::State::Unknown;
    landfall.look();
    ck("the next time, the game finds it", until(settled, 10) && landfall.isOwn());
    fs::copy_file(landfall.program(), mine / "bin/landfall");
    landfall.m_state = LandfallApp::State::Unknown;
    landfall.look();
    ck("the one in the settings goes first", until(settled, 10) && landfall.isReady() && landfall.program() == mine / "bin/landfall");
    std::ofstream(mine / "bin/format") << "7";
    landfall.m_state = LandfallApp::State::Unknown;
    landfall.look();
    ck("unless it doesn't fit", until(settled, 10) && landfall.isOwn() && landfall.trouble().empty());
    fs::remove(mine / "bin/landfall");
    const auto before = map->m_view.toMap({ 300, 300 });
    drag({ 300, 300 }, { 400, 350 });
    ck("dragging moves the map along with the mouse", glm::distance(map->m_view.toMap({ 400, 350 }), before) < 1e-6 && !map->m_region);

    map->m_view.show({ 64.15, -21.95 }, 0.9);
    g.run(2);
    const auto spot = map->m_view.toMap({ 700, 400 });
    move({ 700, 400 });
    g.currentScene()->doAction(Action(InputAction::MouseWheelScroll, "START", 1.0f, sf::Vector2i(700, 400)));
    ck("the wheel zooms to the mouse", glm::distance(map->m_view.toMap({ 700, 400 }), spot) < 1e-4);

    map->m_isDrawing = true;
    drag({ 500, 350 }, { 640, 470 });
    ck("drawing makes a region and is over then", map->m_region && !map->m_isDrawing && map->m_region->rows >= 3);
    const auto corner = map->m_view.toScreen({ map->m_region->north, map->m_region->west });
    ck("it begins where the drag did", glm::distance(corner, glm::dvec2(500, 350)) < 1.0);
    ck("and is called after the town nearby", map->m_region->title == "Reykjavík");
    const int rows = map->m_region->rows;
    drag(corner + 20.0, corner + glm::dvec2(60, 50));
    ck("dragging it moves it", glm::distance(map->m_view.toScreen({ map->m_region->north, map->m_region->west }), corner + glm::dvec2(40, 30)) < 1.5 && map->m_region->rows == rows);
    map->m_region->rows = map->m_region->cols = 5;
    g.snap("location_region");

    // One that fails
    map->m_region->title = "Trouble", map->m_isNamed = true;
    map->build();
    ck("it is being built", map->m_builder->isBusy());
    ck("and that comes to an end", until([&] { return !map->m_builder->isBusy(); }, 20));
    ck("the player reads why it failed", map->m_builder->trouble().contains("too busy") && map->m_builder->finished().empty());
    ck("the region is still there to try again", map->m_region.has_value());
    ck("and the list is as it was", menu->m_locations.all().size() == 1);
    g.snap("location_trouble");

    // And one that works, while the player is elsewhere
    map->m_region->title = "Reykjavík";
    map->build();
    g.run(5);
    g.snap("location_building");
    g.act(InputAction::Quit);
    g.run(2);
    ck("the menu is back, and it goes on", g.currentScene() == menu && menu->m_builder->isBusy());
    g.act(InputAction::Play);
    ck("it is ready after a while", until([&] { return !menu->m_builder->isBusy(); }, 40) && menu->m_builder->trouble().empty());
    g.run(2);
    ck("and joins the open list", menu->m_items.size() == 4 && menu->m_items[1].label == "Reykjavík");
    ck("as a single file, and nothing is left of what it was made from", fs::exists(mine / "locations/Reykjavik.region") && !fs::exists(mine / "locations/building"));
    g.snap("location_list");
    ck("a second one of that name is refused", menu->m_locations.isTaken("reykjavik"));

    g.act(InputAction::Down), g.act(InputAction::Play);
    g.wait(4);
    auto camp = std::dynamic_pointer_cast<Scene_IC_Camp>(g.currentScene());
    ck("the game starts there", camp && camp->m_terrainStreamer->getManifest().name == "Reykjavik" && std::abs(camp->m_latitude - 64.0f) < 1.0f);
    if (!camp) return 1;
    const auto at = camp->m_homeLocationXZ;
    const float ground = camp->heightAt(at.x, at.y), away = glm::distance(glm::vec2(at.x, at.y), glm::vec2(2560.0f));
    printf("  starts %.0f m from the middle, %.1f m above the sea\n", away, ground);
    ck("on dry land by the shore", ground > 1.0f && ground < 15.0f && away > 600 && away < 900);
    ck("with all four vehicles", camp->m_vehicles->m_vehicles.size() == 4);
    ck("no OpenGL errors", glErrs == 0);
    g.snap("location_start");
    g.act(InputAction::Quit);
    g.act(InputAction::Play);
    ck("the menu remembers where the last game was", menu->m_selectedMenuIndex == 1);

    // Away with it
    g.act(InputAction::Down), g.act(InputAction::Play);
    ck("it is offered to be deleted, and St. John's is not", menu->m_page == Scene_Menu::Page::Delete && menu->m_items.size() == 2 && menu->m_items[0].label == "Reykjavík");
    ck("pressing twice doesn't pick one", menu->m_selectedMenuIndex == 1);
    g.act(InputAction::Up), g.act(InputAction::Play);
    ck("the game asks first, and begins with no", menu->m_page == Scene_Menu::Page::Sure && menu->m_items[menu->m_selectedMenuIndex].label == "Keep It");
    ck("it knows that a game goes on there, and shows a picture", menu->isPlayedIn(*menu->m_doomed) && menu->m_portrait);
    g.snap("location_delete");
    g.act(InputAction::Play);
    ck("no keeps it", menu->m_page == Scene_Menu::Page::Delete && fs::exists(mine / "locations/Reykjavik.region"));
    g.act(InputAction::Up), g.act(InputAction::Play), g.act(InputAction::Back);
    ck("and so does going back", menu->m_page == Scene_Menu::Page::Delete && fs::exists(mine / "locations/Reykjavik.region"));
    camp.reset();
    g.act(InputAction::Up), g.act(InputAction::Play), g.act(InputAction::Down), g.act(InputAction::Play);
    g.run(2);
    ck("yes deletes it, and ends the game there", !fs::exists(mine / "locations/Reykjavik.region") && !g.scene("CAMP") && !menu->m_locations.isTaken("Reykjavik"));
    ck("without any left, New Game is as it was", menu->m_page == Scene_Menu::Page::NewGame && menu->m_items.size() == 2);
    g.act(InputAction::Back), g.act(InputAction::Down), g.act(InputAction::Play);
    g.run(2);
    ck("and there is no game to resume", g.currentScene() == menu && glErrs == 0);
    g.act(InputAction::Up), g.act(InputAction::Play);

    // Many of them
    for (int i = 0; i < 20; ++i) menu->m_items.insert(menu->m_items.begin(), { "Place " + std::to_string(i), [] {} });
    menu->select(0);
    g.act(InputAction::Up);
    ck("a long list scrolls", menu->m_firstShown > 0 && menu->m_selectedMenuIndex == menu->m_items.size() - 1);
    g.snap("location_long_list");
    printf("%d failures\n", failures);
    return failures != 0;
}
