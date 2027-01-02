/**
 * @file PlayersGame.cpp
 * @brief The game as players get it: without the file that brings the tools, it has none of them.
 */

#include "Harness.h"
#include "core/Workshop.h"
#include "scenes/Scene_Menu.h"

#include <filesystem>
#include <fstream>

const sf::Vector2u testWindow{1280, 720};
namespace fs = std::filesystem;

int main()
{
    // The same folder, but for that file
    const fs::path here = fs::current_path(), folder = here.parent_path() / "run_players";
    fs::remove_all(folder), fs::create_directory(folder);
    for (const auto& item : fs::directory_iterator(here))
        if ((item.is_symlink() || item.path().extension() == ".txt" || item.path().extension() == ".json") && item.path().filename() != "workshop.json") fs::create_symlink(item.path(), folder / item.path().filename());

    const auto says = [&](const char* words) { std::ofstream(folder / "tried.json") << words; return Workshop::hasTools((folder / "tried.json").string()); };
    ck("the tools are here where the file is", Workshop::hasTools());
    ck("only if it says so", says(R"({"tools": true})") && !says(R"({"tools": false})") && !says(R"({"tools": "no"})") && !says("{}") && !says("[]") && !says("{") && !says(""));
    fs::remove(folder / "tried.json");
    fs::current_path(folder);
    ck("and not without it", !Workshop::hasTools());

    TestGame g;
    ck("one can play", g.camp != nullptr);
    if (!g.camp) return 1;
    const sf::Keyboard::Scancode key = sf::Keyboard::Scancode::F12;
    g.handle(key, true), g.run(1), g.handle(key, false), g.run(1);
    ck("F12 opens nothing", !g.camp->m_showGUI);

    g.act(InputAction::Quit);
    g.run(2);
    auto menu = std::dynamic_pointer_cast<Scene_Menu>(g.currentScene());
    ck("the menu comes back", menu != nullptr);
    if (!menu) return 1;
    const auto labels = [&] { std::vector<std::string> all; for (const auto& item : menu->m_items) all.push_back(item.label); return all; };
    ck("it only has what one needs to play", labels() == std::vector<std::string>{"New Game", "Resume Game", "Options"});
    g.snap("players_menu");

    // With a region there, which can be played and not deleted
    fs::create_directory("locations"), fs::copy_file(fs::canonical("StJohns.region"), "locations/Elsewhere.region");
    menu->showLocations();
    ck("a region can be played, but not deleted", menu->m_locations.all().size() == 2 && labels().size() == 3 && labels().back() == "Back");
    menu->goBack();

    g.act(InputAction::Down), g.act(InputAction::Play), g.run(2);
    ck("Resume Game goes back to it", g.currentScene() == g.camp);
    ck("no OpenGL errors", glErrs == 0);
    fs::current_path(here), fs::remove_all(folder);
    return failures != 0;
}
