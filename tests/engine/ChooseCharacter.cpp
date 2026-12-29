/**
 * @file ChooseCharacter.cpp
 * @brief A new game: the characters line up in the world, the player picks one with keys or mouse, and plays on as it.
 */

#include "Harness.h"
#include "scenes/Scene_Menu.h"
#include <fstream>

const sf::Vector2u testWindow{1280, 720};

int main()
{
    {
        // As in bin/open_world.txt: choosing, and nobody else around
        {
            std::ifstream from("open_world.txt");
            std::ofstream to("choose_world.txt");
            for (std::string line; std::getline(from, line);)
                if (!line.starts_with("Fancies")) to << line << "\n";
            to << "Character choose\n";
        }
        TestGame g;
        const auto newGame = [&](float hour)
        {
            g.changeScene("CAMP", std::make_shared<Scene_IC_Camp>(g, "choose_world.txt"), false, true);
            g.camp = std::dynamic_pointer_cast<Scene_IC_Camp>(g.currentScene());
            g.camp->m_overlay->m_drawGrid = false;
            g.camp->m_gameTimeOfDay = hour;
        };
        const auto pressed = [&](std::string_view action)
        {
            g.act(action);
            g.currentScene()->doAction(Action(std::string(action), "END"));
        };
        newGame(7.25f);
        auto c = g.camp.get();
        ck("starts in the dark, choosing", c->m_select && c->m_curtain == 1 && !c->m_played->m_playsCharacter);
        ck("with the mouse free to point", !g.isMouseCaptured());
        g.wait(3);
        ck("the curtain opens", c->m_select->hasBegun() && c->m_curtain == 0);
        auto& all = c->m_select->candidates();
        ck("three to choose from", all.size() == 3);
        ck("by their names", all[0].name == "Tomosuke" && all[0].nickname == "Tomo" && all[1].name == "Yarō" &&
                                 all[2].name == "Ojō" && all[2].nickname.empty());
        ck("and nobody else of their kind", c->m_entityManager.getEntities("orbFancy").size() == 3);
        ck("Yaro first", c->m_select->chosen() == 1);
        const auto pos = [&](int i)
        {
            return c->m_entityManager.getTransform(all[i].entity).pos;
        };
        const auto look = [&](int i)
        {
            return c->m_entityManager.getTransform(all[i].entity).orientation() * glm::vec3(0, 0, -1);
        };
        const auto hops = [&](int who)
        {
            float low = 1e9f, high = -1e9f;
            sf::Clock clock;
            while (clock.getElapsedTime().asSeconds() < 1.2f)
            {
                g.run(1);
                low = std::min(low, pos(who).y), high = std::max(high, pos(who).y);
            }
            return high - low;
        };
        g.snap("choose_yaro");
        const float shows = hops(1), waits = hops(0);
        printf("  the chosen one hops %.2f m, another %.2f m\n", shows, waits);
        ck("the chosen one hops, the others stay down", shows > .25f && waits < .1f);
        const auto eye = c->m_entityManager.getTransform(c->m_camera).pos;
        const glm::vec3 toCamera = glm::normalize(glm::vec3(eye.x - pos(1).x, 0, eye.z - pos(1).z));
        ck("facing the camera", glm::dot(look(1), toCamera) > .9f && glm::dot(look(0), toCamera) > .5f);

        pressed(InputAction::MoveRight);
        ck("D goes to the right", c->m_select->chosen() == 2);
        g.wait(1);
        g.snap("choose_ojo");
        pressed(InputAction::MoveRight);
        ck("and round to the other end", c->m_select->chosen() == 0);
        g.wait(1);
        g.snap("choose_tomo");
        pressed(InputAction::MoveLeft);
        pressed(InputAction::MoveLeft);
        ck("A goes to the left", c->m_select->chosen() == 1);

        // The mouse: over the leftmost one, and next to them all
        g.wait(1);
        const auto pixel = [&](int i)
        {
            const auto p = pos(i);
            const glm::vec4 at = c->cameraMatrix() * glm::vec4(p.x, p.y, p.z, 1);
            return sf::Vector2i((at.x / at.w * .5f + .5f) * 1280, (.5f - at.y / at.w * .5f) * 720);
        };
        ck("they stand from left to right",
           pixel(0).x < pixel(1).x && pixel(1).x < pixel(2).x && pixel(0).x > 100 && pixel(2).x < 1180);
        c->doAction(Action(InputAction::MouseMove, "START", pixel(0)));
        ck("pointing at one chooses it", c->m_select->chosen() == 0);
        c->doAction(Action(InputAction::MouseMove, "START", sf::Vector2i(5, 5)));
        ck("pointing at nobody changes nothing", c->m_select->chosen() == 0);
        c->doAction(Action(InputAction::LeftClick, "START", sf::Vector2i(5, 5)));
        ck("nor does clicking there", !c->m_select->isConfirmed());

        // Out to the menu and back
        g.act(InputAction::Quit);
        g.run(5);
        g.changeScene("CAMP", nullptr, false, false);
        g.run(5);
        ck("still choosing after a visit to the menu", c->m_select && !g.isMouseCaptured());

        const auto at = pixel(2);
        c->doAction(Action(InputAction::LeftClick, "START", at));
        ck("clicking on one picks it", c->m_select->chosen() == 2 && c->m_select->isConfirmed());
        const auto picked = all[2].entity;
        const auto place = pos(2);
        g.wait(3);
        ck("the game starts as that one", !c->m_select && c->m_played->m_playsCharacter && c->m_played->m_character == picked &&
                                              Assets::Instance().getOrbFancyName(c->m_played->m_characterKind) == "Ojo");
        const auto now = c->m_entityManager.getTransform(c->m_player).pos;
        ck("from where it stood", std::hypot(now.x - place.x, now.z - place.z) < 1);
        ck("alone, in full sight, with the mouse to turn it",
           c->m_entityManager.getEntities("orbFancy").size() == 1 && c->m_curtain == 0 && g.isMouseCaptured());
        bool owned = true;
        for (int i = 0; i < int(c->m_orbs->m_orbPhysics.bodies().size()); i++)
        {
            const auto owner = c->m_orbs->m_orbPhysics.bodies()[i].owner;
            owned &= c->m_entityManager.hasOrb(owner) && c->m_entityManager.getOrb(owner).body == i;
        }
        ck("every orb knows its body", owned);
        g.snap("chosen");
        c->m_entityManager.getInput(c->m_player).forward = true;
        g.wait(1.5f);
        const auto then = c->m_entityManager.getTransform(c->m_player).pos;
        ck("and it goes where it is told", std::hypot(then.x - now.x, then.z - now.z) > 4);
        c->m_entityManager.getInput(c->m_player).forward = false;
        pressed(InputAction::SwitchView);
        g.wait(.5f);
        ck("V still switches to walking", !c->m_played->m_playsCharacter && c->m_entityManager.getEntities("orbFancy").empty());

        // At night, and with Enter
        newGame(23.5f);
        c = g.camp.get();
        g.wait(2.5f);
        g.snap("choose_night");
        pressed(InputAction::Play);
        g.wait(2);
        ck("Enter starts with Yaro",
           c->m_played->m_playsCharacter && Assets::Instance().getOrbFancyName(c->m_played->m_characterKind) == "Yaro");
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures ? 1 : 0;
}
