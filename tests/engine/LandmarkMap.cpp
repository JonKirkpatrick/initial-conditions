/**
 * @file LandmarkMap.cpp
 * @brief The map of a region's landmarks: reaching it, moving it, and picking landmarks on it and from the list.
 *
 * REGION=file.region takes pictures of another region instead.
 */

#include "Harness.h"
#include "scenes/Scene_Landmarks.h"
#include "scenes/Scene_Menu.h"
#include <filesystem>

const sf::Vector2u testWindow{1920, 1080};
namespace fs = std::filesystem;

int main()
{
    TestGame g;
    const auto until = [&](auto ready, float most)
    {
        sf::Clock clock;
        while (!ready() && clock.getElapsedTime().asSeconds() < most) g.run(1);
        return ready();
    };
    const auto mouse = [&](glm::dvec2 at, const char* type) { g.currentScene()->doAction(Action(std::string(InputAction::LeftClick), type, sf::Vector2i(at.x, at.y))); };
    const auto move  = [&](glm::dvec2 at) { g.currentScene()->doAction(Action(std::string(InputAction::MouseMove), "START", sf::Vector2i(at.x, at.y))); };
    const auto click = [&](glm::dvec2 at) { move(at), mouse(at, "START"), mouse(at, "END"), g.run(2); };

    g.act(InputAction::Quit);
    g.run(2);
    auto menu = std::dynamic_pointer_cast<Scene_Menu>(g.currentScene());
    menu->m_locations.m_folder = "no_locations";

    if (const char* other = getenv("REGION"))
    {
        Location location;
        location.title = fs::path(other).stem().string(), location.land = other;
        auto map = std::make_shared<Scene_Landmarks>(g, location, std::make_shared<LandmarkBuilder>(), std::make_shared<LandmarkQueue>(), std::make_shared<SharedLibrary>());
        g.changeScene("LANDMARKS", map, false, true);
        until([&] { return !map->m_painting.valid(); }, 30);
        g.run(2), g.snap("landmarks_other");
        map->step(1), g.run(3), g.snap("landmarks_other_first");
        return 0;
    }

    // Through the menu
    for (int i = 0; i < 3; ++i) g.act(InputAction::Down);
    ck("the menu has an item for it", menu->m_items[menu->m_selectedMenuIndex].label == "Landmarks");
    g.act(InputAction::Play);
    g.run(2);
    ck("it asks which location", menu->m_page == Scene_Menu::Page::Landmarks && menu->m_items.size() == 2 && menu->m_items[0].label == "St. John's");
    g.snap("landmarks_menu");
    g.act(InputAction::Back);
    ck("and back leads to the main menu", menu->m_page == Scene_Menu::Page::Main);
    menu->showLandmarks();
    sf::Clock clock;
    g.act(InputAction::Play);
    printf("  opens in %.0f ms\n", clock.getElapsedTime().asSeconds() * 1000);
    auto map = std::dynamic_pointer_cast<Scene_Landmarks>(g.currentScene());
    ck("then the map opens", map != nullptr);
    if (!map) return 1;
    ck("with the small picture first", map->m_painting.valid() && map->m_map.m_metresPerPixel > 50); // Before any frame, as the other may be ready by then
    g.run(2);
    g.snap("landmarks_first");
    ck("the land is there soon", until([&] { return !map->m_painting.valid(); }, 60) && map->m_map.m_metresPerPixel < 9);
    printf("  painted after %.1f s\n", clock.getElapsedTime().asSeconds());
    g.run(2);
    g.snap("landmarks_all");

    const auto place = [&](const char* name) { return std::ranges::find(map->m_landmarks, std::string(name), &Landmark::name) - map->m_landmarks.begin(); };
    const size_t tower = place("Cabot Tower");
    ck("it knows the landmarks, and five with models", map->m_landmarks.size() > 40 && tower < map->m_landmarks.size() && map->isMade(map->m_landmarks[tower])
                                                           && std::ranges::count_if(map->m_landmarks, [&](const Landmark& one) { return map->isMade(one); }) == 5);

    // Moving and zooming
    RegionView& view = map->m_view;
    const glm::dvec2 pixel(500, 400), under = view.toWorld(pixel);
    const double     far = view.scale;
    move(pixel);
    for (int i = 0; i < 5; ++i) map->doAction(Action(std::string(InputAction::MouseWheelScroll), "START", 1.f, sf::Vector2i(500, 400)));
    g.run(2);
    ck("the wheel comes closer to where the mouse is", view.scale < far * .5 && glm::distance(view.toWorld(pixel), under) < 1);
    const glm::dvec2 held = view.toWorld({600, 500});
    move({600, 500}), mouse({600, 500}, "START"), move({700, 560}), move({800, 620}), mouse({800, 620}, "END");
    g.run(1);
    ck("dragging moves it along, and picks nothing", glm::distance(view.toWorld({800, 620}), held) < 1 && !map->m_selected);
    for (int i = 0; i < 60; ++i) map->doAction(Action(std::string(InputAction::MouseWheelScroll), "START", -1.f, sf::Vector2i(500, 400)));
    g.run(1);
    ck("nobody gets lost far out", std::abs(view.scale - view.furthest()) < 1e-6);

    // Picking
    map->select(tower, true);
    g.run(3);
    ck("one from the list comes to the middle", glm::distance(view.middle, glm::dvec2(map->m_landmarks[tower].at)) < 1 && view.scale < 3);
    g.snap("landmarks_tower");
    map->m_selected.reset();
    click(view.size / 2.0);
    ck("a click on the map picks it as well", map->m_selected == tower);
    const glm::dvec2 before = view.middle;
    click(view.toScreen({view.middle.x + 400, view.middle.y + 250}));
    ck("one beside it lets go, and moves nothing", !map->m_selected && view.middle == before);
    const size_t basilica = std::ranges::find(map->m_landmarks, std::string("way/39248805"), &Landmark::id) - map->m_landmarks.begin();
    map->select(basilica, true);
    view.scale = .6;
    g.run(3);
    g.snap("landmarks_outline");
    const Landmark& church = map->m_landmarks[basilica];
    click(view.toScreen(church.inWorld(church.shape[0] * .8f)));
    ck("its outline can be clicked, not only its pin", map->m_selected == basilica);

    map->m_search = "TOWER", map->filter();
    ck("letters find some of them", !map->m_listed.empty() && map->m_listed.size() < 10 && std::ranges::contains(map->m_listed, tower));
    map->m_selected.reset();
    g.act(InputAction::Down);
    ck("the cross steps through those", map->m_selected == map->m_listed.front());
    g.act(InputAction::Up);
    ck("and round again", map->m_selected == map->m_listed.back());
    g.run(2), g.snap("landmarks_search");
    map->m_search = "qqqq", map->filter();
    g.act(InputAction::Down);
    g.run(1);
    map->m_search.clear(), map->filter();

    // With a controller
    map->m_selected.reset();
    view.showAll();
    PadState pad;
    pad.gas = 1, pad.left = {1, 0};
    const double x = view.middle.x;
    g.m_readPad = [&] { return pad; };
    g.run(20);
    ck("a controller moves and zooms", view.scale < view.furthest() && view.middle.x > x);
    pad = {};
    g.run(2);

    // How long it takes
    glFinish();
    clock.restart();
    for (int i = 0; i < 100; ++i) view.middle.x += 3, g.run(1);
    glFinish();
    printf("  %.2f ms a frame while it moves, all of it in view\n", clock.restart().asSeconds() * 10);
    g.run(100);
    glFinish();
    printf("  %.2f ms while it rests\n", clock.getElapsedTime().asSeconds() * 10);

    // Away, also while it is still painting
    std::weak_ptr<Scene> gone = map;
    map.reset();
    g.act(InputAction::Quit);
    g.run(2);
    ck("back in the menu, and the map is gone", g.currentScene() == menu && gone.expired());
    menu->showLandmarks();
    g.act(InputAction::Play);
    g.run(1);
    clock.restart();
    g.act(InputAction::Quit);
    g.run(2);
    ck("it can be left at once", g.currentScene() == menu && clock.getElapsedTime().asSeconds() < 2);

    // A region from before there were landmarks, and a file that is none
    fs::copy_file("StJohns.region", "old.region", fs::copy_options::overwrite_existing);
    RegionFile::replace("old.region", { { { "LMRK" }, {} } });
    Location old;
    old.title = "Old", old.land = "old.region";
    g.changeScene("LANDMARKS", std::make_shared<Scene_Landmarks>(g, old, menu->m_landmarkBuilder, menu->m_landmarkQueue, menu->m_library), false, true);
    until([&] { return !std::static_pointer_cast<Scene_Landmarks>(g.currentScene())->m_painting.valid(); }, 60);
    g.run(2);
    g.act(InputAction::Down);
    g.snap("landmarks_none");
    ck("a region without any says so", std::static_pointer_cast<Scene_Landmarks>(g.currentScene())->m_landmarks.empty());
    old.land = "nowhere.region";
    g.changeScene("LANDMARKS", std::make_shared<Scene_Landmarks>(g, old, menu->m_landmarkBuilder, menu->m_landmarkQueue, menu->m_library), false, true);
    g.run(3);
    g.act(InputAction::Down), click({500, 500});
    ck("a file that isn't there does no harm", !std::static_pointer_cast<Scene_Landmarks>(g.currentScene())->m_missing.empty());
    g.act(InputAction::Quit);
    g.run(2);
    ck("no OpenGL errors", glErrs == 0 && g.currentScene() == menu);
    fs::remove("old.region");
    printf("%d failures\n", failures);
    return failures != 0;
}
