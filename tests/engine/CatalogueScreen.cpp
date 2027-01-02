/**
 * @file CatalogueScreen.cpp
 * @brief The catalogue of shared landmarks: getting it, finding one, looking at its model, and finding it in the world. Its argument is the folder of the repository.
 *
 * CATALOGUE=settings.json takes pictures of another catalogue instead.
 */

#include "Harness.h"
#include "scenes/Scene_Catalogue.h"
#include "scenes/Scene_Landmarks.h"
#include "scenes/Scene_Menu.h"
#include <filesystem>
#include <format>
#include <fstream>

const sf::Vector2u testWindow{1920, 1080};
namespace fs = std::filesystem;

int main(int, char** arguments)
{
    const fs::path root = arguments[1], mine = fs::absolute("catalogue_screen");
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
    menu->m_locations.m_folder = "no_locations";
    fs::remove_all(mine);
    fs::create_directories(mine);
    const auto library = [&](const std::string& settings) { return std::make_shared<SharedLibrary>(settings, mine / "kept", LandmarkShelf(mine / "shelf")); };

    if (const char* other = getenv("CATALOGUE"))
    {
        Scene_Catalogue* scene = nullptr;
        auto shown = std::make_shared<Scene_Catalogue>(g, library(other), std::vector<Location>{});
        scene = shown.get();
        g.changeScene("CATALOGUE", shown, false, true);
        until([&] { return !scene->m_library->isRefreshing(); }, 60);
        printf("%s\n", scene->m_library->trouble().c_str());
        scene->step(1), g.run(4), g.snap("catalogue_other");
        for (std::size_t i = 0; i < std::min<std::size_t>(scene->m_found.size(), 8); ++i)
        {
            scene->select(i), scene->see();
            until([&] { return !scene->m_preview.isEmpty() || !scene->m_library->whyNot(*scene->selected()).empty(); }, 60);
            g.run(2), g.snap("catalogue_other_" + std::to_string(i));
        }
        return 0;
    }

    ck("there is something to look at", std::system(("python3 '" + (root / "tests/helpers/make_catalogue.py").string() + "' '" + (root / "bin/models").string() + "' '" + (mine / "assets").string() + "'").c_str()) == 0);
    std::ofstream(mine / "settings.json") << "{\"folder\": \"" << (mine / "assets").string() << "\"}";
    std::ofstream(mine / "offline.json") << "{\"download\": \"file:///nowhere\"}";

    // A region with three of them, one of which has been drawn anew since
    const auto landmark = [](const char* id, const char* name, int x, const char* more) { return std::format(R"({{"id":"{}","name":"{}","kind":"building","at":[{},7202],"latLon":[47.567,-52.71],"turned":30{},"outline":[[-6,-15],[6,-15],[6,11],[-6,11]]}})", id, name, x, more); };
    const std::string marks = "{\"landmarks\":[" + landmark("way/990000001", "Testing Basilica", 11549, "") + "," + landmark("way/990000077", "Tower of Trials", 11800, ",\"wikidata\":\"Q990000002\"") + "," + landmark("way/990000004", "Damaged House", 11900, "") + "," + landmark("way/990000009", "Nobody's House", 12000, "") + "]}";
    const std::string region = (mine / "Town.region").string();
    fs::copy_file("StJohns.region", region);
    RegionFile::replace(region, {{{"LMRK"}, {marks.begin(), marks.end()}}});
    Location town;
    town.title = "Town", town.land = region;

    // Through the menu, and without the internet
    menu->m_library = library((mine / "offline.json").string());
    for (int i = 0; i < 4; ++i) g.act(InputAction::Down);
    ck("the menu has an item for it", menu->m_items[menu->m_selectedMenuIndex].label == "Catalogue");
    g.act(InputAction::Play);
    g.run(2);
    auto scene = std::dynamic_pointer_cast<Scene_Catalogue>(g.currentScene());
    ck("then it opens", scene != nullptr);
    ck("without the internet it says so", until([&] { return !scene->m_library->isRefreshing(); }, 20) && !scene->m_library->trouble().empty() && scene->m_found.empty());
    g.run(2), g.snap("catalogue_offline");
    g.act(InputAction::Quit);
    g.run(3);
    ck("and back leads to the menu", g.currentScene() == menu);

    menu->m_library = library((mine / "settings.json").string());
    SharedLibrary& shared = *menu->m_library;
    const auto open = [&]
    {
        auto opened = std::make_shared<Scene_Catalogue>(g, menu->m_library, std::vector<Location>{ town });
        g.changeScene("CATALOGUE", opened, false, true);
        g.run(2);
        return opened;
    };
    scene = open();
    ck("the catalogue arrives", until([&] { return scene->m_found.size() == 4; }, 20) && shared.trouble().empty());
    scene->step(1);
    g.run(3), g.snap("catalogue_pictures");
    ck("with pictures", scene->pictureOf(*scene->selected()) != nullptr);
    scene->m_search = "chateau", scene->filter();
    ck("searching finds another name", scene->m_found.size() == 1);
    scene->m_search.clear(), scene->m_isOnlyMine = true, scene->filter();
    ck("only those of the player's locations", scene->m_found.size() == 3);
    scene->m_isOnlyMine = false, scene->filter();

    const auto pick = [&](const char* id) { for (std::size_t i = 0; i < scene->m_found.size(); ++i) if (shared.catalogue().all()[scene->m_found[i]].id == id) scene->select(i); g.run(1); };
    pick("way/990000001");
    g.act(InputAction::Play);
    ck("its model can be seen", until([&] { return !scene->m_preview.isEmpty(); }, 20) && scene->m_isSeeing);
    ck("without being kept", shared.shelf().all().empty() && scene->stateOf(*scene->selected()) == Scene_Catalogue::State::Away);
    scene->m_isTurning = false;
    g.run(2), g.snap("catalogue_model");
    const float before = scene->m_view.around;
    const auto mouse = [&](std::string_view name, const char* type, int x, int y) { scene->doAction(Action(std::string(name), type, sf::Vector2i(x, y))); };
    mouse(InputAction::MouseMove, "START", 400, 400), mouse(InputAction::LeftClick, "START", 400, 400), mouse(InputAction::MouseMove, "START", 700, 300), mouse(InputAction::LeftClick, "END", 700, 300);
    g.run(2);
    ck("dragging turns it", std::abs(scene->m_view.around - before) > .5f);
    g.snap("catalogue_model_turned");
    g.act(InputAction::Action);
    ck("it can be kept", until([&] { return shared.waiting() == 0; }, 20) && shared.shelf().all().contains("way/990000001") && scene->stateOf(*scene->selected()) == Scene_Catalogue::State::Here);
    g.run(2), g.snap("catalogue_kept");
    g.act(InputAction::Quit);
    g.run(2);
    ck("back leads to the pictures first", g.currentScene() == scene && !scene->m_isSeeing);
    pick("way/990000002");
    g.act(InputAction::Action);
    ck("one that was drawn anew is kept for the new one", until([&] { return shared.waiting() == 0; }, 20) && shared.shelf().all().contains("way/990000077") && !shared.shelf().all().contains("way/990000002"));
    pick("way/990000004");
    g.act(InputAction::Action);
    ck("a damaged one never gets in", until([&] { return shared.waiting() == 0; }, 20) && shared.whyNot(*scene->selected()).contains("damaged") && shared.shelf().all().size() == 2);
    g.run(2), g.snap("catalogue_damaged");

    // On the map of the region
    shared.shelf().putAway("way/990000001");
    auto map = std::make_shared<Scene_Landmarks>(g, town, menu->m_landmarkBuilder = std::make_shared<LandmarkBuilder>("landmark_maker.json", "../tools/landmarks/maker.py", LandmarkShelf(mine / "shelf")), menu->m_landmarkQueue, menu->m_library);
    g.changeScene("LANDMARKS", map, false, true);
    g.run(2);
    ck("the map knows what is shared, and what is there", map->shared(map->m_landmarks[0]) && !map->shared(map->m_landmarks[1]) && map->isMade(map->m_landmarks[1]) && !map->shared(map->m_landmarks[3]));
    map->step(1), g.run(3), g.snap("catalogue_map");
    g.act(InputAction::Action);
    ck("the button gets it, and no agent starts", !menu->m_landmarkBuilder->isBusy() && until([&] { return map->isMade(map->m_landmarks[0]); }, 20));
    g.run(2), g.snap("catalogue_map_made");
    map->turnPage(), g.run(3), g.snap("catalogue_map_many");

    // Sharing one of the player's own
    map->turnPage();
    const fs::path own = mine / "shelf/way-990000009";
    fs::create_directories(own);
    fs::copy_file("models/cabot_tower.glb", own / "model.glb");
    std::ofstream(own / "recipe.json") << "{\"parts\":[]}", std::ofstream(own / "landmark.json") << "{\"osm\":\"way/990000009\"}";
    std::ofstream(own / "photos.json") << R"([{"title":"A.jpg","by":"Ann","licence":"CC0","chosen":true}])";
    map->lookAtShelf(), map->select(3, true), g.run(3), g.snap("catalogue_share_button");
    std::vector<std::string> opened;
    std::string copied;
    ShareForm& form = map->m_form;
    form.m_open = [&](const std::string& address) { opened.push_back(address); };
    form.m_copy = [&](const std::string& text) { copied = text; }; // The clipboard is the player's
    map->share(map->m_landmarks[3]);
    g.run(3), g.snap("catalogue_share_empty");
    ck("the form knows its name and where others are", form.isOpen() && form.m_words.title == "Nobody's House" && form.m_words.where == "St. John's, Newfoundland");
    g.act(InputAction::Down);
    ck("the list stays as it is meanwhile", map->m_selected == 3u);
    form.m_words.description = "A white house by the harbour with a red door, where nobody has ever been seen to live", form.m_words.tags = { "home", "historic" }, form.m_isAgreed = true;
    g.run(3), g.snap("catalogue_share_filled");
    form.send(), g.run(3), g.snap("catalogue_share_sent");
    ck("then the page is opened with everything in it", opened.size() == 1 && opened[0].starts_with("https://github.com/") && opened[0].contains("landmark%0A") && opened[0].size() < LONGEST_LINK && form.m_isSent);
    std::string much;
    for (unsigned i = 0, x = 1; i < 9000; ++i) much += static_cast<char>('a' + (x = x * 1103515245 + 12345) / 65536 % 26);
    std::ofstream(own / "recipe.json") << "{\"note\":\"" << much << "\"}";
    form.send(), g.run(3), g.snap("catalogue_share_copied");
    ck("a large one is copied instead", form.m_isCopied && opened.size() == 2 && opened[1].size() < 500 && copied == form.m_letter);
    g.act(InputAction::Quit);
    g.run(2);
    ck("back leads to the list first", !form.isOpen() && g.currentScene() == map);
    shared.shelf().putAway("way/990000009");

    // In the world
    g.camp = std::make_shared<Scene_IC_Camp>(g, region);
    g.changeScene("CAMP", g.camp, false, true);
    g.camp->m_madeLandmarks->m_shelf = LandmarkShelf(mine / "shelf");
    g.camp->m_madeLandmarks->refresh();
    g.run(3);
    int standing = 0;
    for (const auto& group : g.camp->m_placedProps->groups())
        for (const ModelInstance& one : group.placed) standing += std::abs(one.positionAndScale.z - 7202) < .1f && (std::abs(one.positionAndScale.x - 11549) < .1f || std::abs(one.positionAndScale.x - 11800) < .1f);
    ck("both stand in the world", standing == 2);

    // Another day, without the internet
    SharedLibrary later((mine / "offline.json").string(), mine / "kept", LandmarkShelf(mine / "shelf"));
    ck("the catalogue is still there the next time", later.catalogue().all().size() == 4 && !later.picture(later.catalogue().all()[0]).empty() && !later.folderOf(*later.catalogue().find(map->m_landmarks[0])).empty());
    ck("no OpenGL errors", glErrs == 0);
    fs::remove(region);
    printf("%d failures\n", failures);
    return failures != 0;
}
