/**
 * @file MakeCritter.cpp
 * @brief The scene where the player describes a critter. The real maker and the real checks, with a stand-in for the agent.
 *
 * It needs Blender. Its argument is the folder of the repository.
 */

#include "Harness.h"
#include "thirdparty/imgui/imgui.h"
#include <csignal>
#include <filesystem>
#include <fstream>

const sf::Vector2u testWindow{1920, 1080};
namespace fs = std::filesystem;

int main(int, char** arguments)
{
    const fs::path root = arguments[1];
    if (std::system("command -v blender > /dev/null") != 0)
    {
        printf("PASS  left out, as there is no Blender here\n");
        return 0;
    }
    // In a folder of its own, away from the critters that the player keeps
    fs::remove_all("studio");
    fs::create_directories("studio");
    std::ofstream("studio/maker.json") << "{\"command\": \"" << (root / "tests/helpers/fake_claude.py").string() << "\", \"rounds\": 5, \"polish\": 1, \"minutes\": 2}";
    {
        std::ifstream from("critter_world.txt");
        std::ofstream to("studio/world.txt");
        for (std::string line; std::getline(from, line);)
            to << (line.starts_with("Critters") ? "Critters ./studio/maker.json" : line) << "\n";
    }

    TestGame g;
    const auto enter = [&]
    {
        g.changeScene("CAMP", std::make_shared<Scene_IC_Camp>(g, "studio/world.txt"), false, true);
        g.camp = std::dynamic_pointer_cast<Scene_IC_Camp>(g.currentScene());
        g.camp->m_studio->m_program = root / "tools/critters/maker.py";
        g.camp->m_studio->check();
        g.wait(2.5f);
    };
    enter();
    auto  c = g.camp.get();
    auto* s = c->m_studio.get();
    const auto key = [&](sf::Keyboard::Scancode code)
    {
        g.handle(code, true);
        g.handle(code, false);
    };
    const auto type = [&](ImGuiKey code)
    {
        ImGui::GetIO().AddKeyEvent(code, true);
        g.run(2);
        ImGui::GetIO().AddKeyEvent(code, false);
        g.run(2);
    };
    const auto until = [&](auto ready, float most)
    {
        sf::Clock clock;
        while (!ready() && clock.getElapsedTime().asSeconds() < most) g.run(1);
        return ready();
    };
    const auto kindOf = [&](const char* name) { return std::ranges::find(c->m_animals->kinds(), name, &Animals::Kind::name); };
    const auto here = [&](const char* name)
    {
        return std::ranges::count_if(c->m_animals->all(), [&](const auto& r) { return c->m_animals->kinds()[r.kind].name == name; });
    };
    ck("nothing is missing on this computer", s->m_missing.empty() && !s->m_checker.isRunning());
    ck("the panel is closed, and the mouse looks around", !s->isOpen() && g.isMouseCaptured());
    ck("nobody is there yet", c->m_animals->all().empty());
    g.snap("critter_empty");

    // Writing
    c->m_entityManager.getInput(c->m_player).forward = true;
    key(sf::Keyboard::Scancode::Enter);
    ck("Enter opens it and frees the mouse", s->isOpen() && !g.isMouseCaptured() && c->isTyping());
    ck("and the player stands still", !c->m_entityManager.getInput(c->m_player).forward);
    g.run(3);
    ck("the text box has the keyboard", ImGui::GetIO().WantTextInput);
    ImGui::GetIO().AddInputCharactersUTF8("A small fôx \"with\" $(touch x); `quotes`");
    g.run(3);
    g.snap("critter_writing");
    ck("what is typed stands in it", s->m_words == "A small fôx \"with\" $(touch x); `quotes`");
    type(ImGuiKey_Escape);
    ck("Escape closes it, and stays in the scene", !s->isOpen() && g.isMouseCaptured() && g.currentScene().get() == c);
    key(sf::Keyboard::Scancode::Enter);
    g.run(3);
    type(ImGuiKey_Enter);
    ck("Enter sends it off", s->isBusy() && !s->isOpen() && s->m_wished.starts_with("A small fôx"));

    // While it is made the game goes on
    int frames = 0, slow = 0;
    float longest = 0;
    bool mended = false;
    sf::Clock whole, frame;
    while (s->isBusy() && whole.getElapsedTime().asSeconds() < 90)
    {
        frame.restart();
        g.run(1);
        const float t = frame.getElapsedTime().asSeconds();
        longest = std::max(longest, t), slow += t > 1 / 30.f, ++frames;
        if (!mended && s->m_stage == CritterStudio::Stage::Mending) mended = true, g.snap("critter_mending");
    }
    printf("  made in %.1f s; %d frames, %d slower than 1/30 s, the longest %.0f ms\n", whole.getElapsedTime().asSeconds(), frames, slow, longest * 1000);
    ck("its mistake goes back to it", mended);
    ck("the critter is there", here("Testling") == 1 && s->m_current && s->m_current->name == "Testling" && s->m_trouble.empty());
    ck("with the last words of the agent", s->m_says == "It is just as you wanted: “small”.");
    ck("the game never waits for it", frames > 60 && longest < .4f); // Other tests may run beside this one
    ck("nothing in the wish was run", !fs::exists("x") && !fs::exists(root / "x"));
    if (here("Testling") == 0) return 1;

    const auto player = c->m_entityManager.getTransform(c->m_player);
    const auto distance = [&](const Animals::Resident& r) { return glm::distance(Heading::flat(r.animal->position()), {player.pos.x, player.pos.z}); };
    ck("close by", distance(c->m_animals->all()[0]) < 12);
    ck("with eyes", c->m_animals->m_eyeInstances.count() == 2);
    g.snap("critter_there");

    // Keeping it, and changing it
    const auto materials = Assets::Instance().m_materials.size();
    const auto kinds = c->m_animals->kinds().size();
    s->keep();
    ck("it can be kept", s->m_current->isKept && fs::exists("studio/critters/Testling/model.glb") && fs::exists("studio/critters/Testling/recipe.json"));
    const auto stood = c->m_animals->all()[0].animal->position();
    const auto coat = [&] { return Assets::Instance().m_materials[Assets::Instance().m_materialIdMap.at("Testling_mid")].albedoTint; };
    const auto red = coat();
    s->wish("make it blue");
    ck("a change begins", s->isBusy());
    until([&] { return !s->isBusy(); }, 60);
    ck("it is blue now", coat().b > coat().r && red.r > red.b);
    ck("still one of it, about where it was", here("Testling") == 1 && glm::distance(stood, c->m_animals->all()[0].animal->position()) < 8);
    ck("in the same places in the tables", Assets::Instance().m_materials.size() == materials && c->m_animals->kinds().size() == kinds);
    ck("and not kept by itself", !s->m_current->isKept);
    key(sf::Keyboard::Scancode::Enter);
    g.run(10);
    g.snap("critter_changed");
    s->keep();
    s->undo();
    g.run(3);
    ck("undone, even after it was saved", coat() == red && here("Testling") == 1);
    s->undo();
    g.run(3);
    ck("and once more brings the change back", coat().b > coat().r);
    s->close();

    // What goes wrong
    s->startAnother();
    s->wish("  a ");
    ck("nothing starts without words", !s->isBusy());
    s->wish("give up");
    until([&] { return !s->isBusy(); }, 20);
    ck("an agent that stops is no harm", !s->m_trouble.empty());
    printf("  %s\n", s->m_trouble.c_str());
    s->wish("wait for ever");
    g.wait(1.5f);
    const pid_t maker = s->m_maker.m_id;
    ck("the next try begins", s->isBusy() && s->m_trouble.empty() && kill(-maker, 0) == 0);
    s->stop();
    g.wait(.3f);
    ck("Stop ends it and all it started", !s->isBusy() && kill(-maker, 0) != 0);

    // Leaving in the middle, and coming back
    s->wish("wait for ever");
    g.wait(1);
    const pid_t left = s->m_maker.m_id;
    g.camp.reset();
    enter();
    c = g.camp.get(), s = c->m_studio.get();
    ck("a new visit stops what was going on", kill(-left, 0) != 0);
    ck("the one that was kept is back", here("Testling") == 1 && kindOf("Testling") != c->m_animals->kinds().end() && !s->m_current);
    ck("in its new colours", coat().b > coat().r);
    ck("no OpenGL errors", glErrs == 0);
    return failures != 0;
}
