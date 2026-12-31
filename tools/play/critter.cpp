/**
 * @file critter.cpp
 * @brief Has critters made in the critter scene, by the real agent, and takes pictures of them.
 *
 * Every argument is a wish. One that starts with + is for a change to the critter before it.
 */

#include "Harness.h"
#include <filesystem>
#include <omp.h>
const sf::Vector2u testWindow{1920, 1080};

int main(int count, char** wishes)
{
    omp_set_num_threads(std::clamp(omp_get_num_procs() / 2, 1, 6)); // As in main.cpp, or nothing is left for the maker
    TestGame g;
    g.changeScene("CAMP", std::make_shared<Scene_IC_Camp>(g, "critter_world.txt"), false, true);
    g.camp = std::dynamic_pointer_cast<Scene_IC_Camp>(g.currentScene());
    auto  c = g.camp;
    auto& s = *c->m_studio;
    auto  root = std::filesystem::current_path();
    while (!std::filesystem::exists(root / "tools/critters/maker.py")) root = root.parent_path();
    s.m_program = root / "tools/critters/maker.py";
    s.check();
    g.wait(4);
    g.snap("critter_start");
    if (getenv("IDLE")) g.wait(25);
    for (int i = 1; i < count; ++i)
    {
        const bool changes = wishes[i][0] == '+';
        if (!changes) s.startAnother();
        s.wish(wishes[i] + changes);
        printf("c_ wish %d: %s\n", i, wishes[i]);
        sf::Clock clock;
        std::string folder = s.m_current ? s.m_current->folder.string() : "", stage;
        int frames = 0;
        float longest = 0;
        while (s.isBusy())
        {
            sf::Clock frame;
            g.run(1);
            longest = std::max(longest, frame.getElapsedTime().asSeconds()), ++frames;
            if (const std::string now = s.progress(); now != stage) printf("c_ %5.1f s  %s\n", clock.getElapsedTime().asSeconds(), (stage = now).c_str()), fflush(stdout);
            if (!s.m_current || s.m_current->folder.string() == folder) continue;
            folder = s.m_current->folder.string();
            printf("c_ %5.1f s  %s is here: %s\n", clock.getElapsedTime().asSeconds(), s.m_current->name.c_str(), folder.c_str());
            g.wait(1.5f);
            g.snap("critter_" + std::to_string(i) + "_arrives");
        }
        printf("c_ %5.1f s  %s %s; %.0f frames per second, the longest took %.0f ms\n", clock.getElapsedTime().asSeconds(), s.m_says.c_str(), s.m_trouble.c_str(), frames / clock.getElapsedTime().asSeconds(), longest * 1000);
        for (int k = 0; k < 3; ++k) g.wait(2.5f), g.snap("critter_" + std::to_string(i) + "_" + std::to_string(k));
    }
}
