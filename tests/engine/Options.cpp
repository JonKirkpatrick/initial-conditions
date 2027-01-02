/**
 * @file Options.cpp
 * @brief The options menu: over the main menu and over the game, with keyboard, mouse and controller, and what it saves.
 *
 * The first argument is the part to run: rules, menu or feel. Every part saves to a file of its own.
 */

#include "Harness.h"
#include "scenes/Scene_Menu.h"

#include <filesystem>
#include <fstream>

const sf::Vector2u testWindow{1280, 720};
using Key = sf::Keyboard::Scancode;
using Device = Bindings::Device;

int main(int, char** arguments)
{
    const std::string part = arguments[1], path = "controls_" + part + ".json";
    std::filesystem::remove(path);
    {
        TestGame g;
        ck("the tests do not use anybody's own controls", !std::filesystem::exists("controls.json"));
        g.m_bindings.load(path);
        PadState pad;
        g.m_readPad = [&] { return pad; };
        auto c = g.camp;
        auto& b = g.m_bindings;
        auto& o = g.m_options;
        auto& E = c->m_entityManager;
        auto& in = E.getInput(c->m_player);
        auto& player = E.getTransform(c->m_player);
        const auto key = [&](Input input) { g.handle(input, true), g.run(1), g.handle(input, false), g.run(1); };
        const auto tap = [&](PadButton button) { pad.set(button, true), g.run(2), pad.set(button, false), g.run(2); };
        const auto rowOf = [&](std::string_view label) { for (std::size_t i = 0; i < o.m_rows.size(); i++) if (o.m_rows[i].label == label) return i; return std::size_t(999); };
        const auto go = [&](std::string_view label) { for (int i = 0; i < 40 && o.m_row != rowOf(label); i++) key(Key::Down); return o.m_row == rowOf(label); };
        const auto desk = [&](std::string_view action) { return b.inputOf(action, Device::Desk); };
        const auto onPad = [&](std::string_view action) { return b.inputOf(action, Device::Pad); };

        if (part == "rules")
        {
            ck("no two actions share a key", [&] { for (auto& x : b.controls()) for (auto& y : {x.desk, x.pad}) if (!b.takenBy(x.action, y).empty()) return false; return true; }());
            using Place = Bindings::Place;
            ck("a button may do one thing on foot and another in a vehicle", b.actionOf(PadButton::LeftTrigger) == InputAction::Focus && b.actionOf(PadButton::LeftTrigger, Place::Vehicle) == InputAction::Brake
                && b.actionOf(PadButton::X) == InputAction::Special && b.actionOf(PadButton::X, Place::Vehicle) == InputAction::SwitchView && b.actionOf(PadButton::A, Place::Vehicle) == InputAction::Jump);
            ck("RB is the special move as well", b.actionOf(PadButton::RB) == InputAction::Special && b.actionOf(PadButton::RB, Place::Aeroplane) == InputAction::RudderRight);
            b.bind(InputAction::Jump, Device::Pad, PadButton::RightClick);
            ck("taking a button that does two things leaves nobody with the same one", onPad(InputAction::Recentre) == Input(PadButton::A) && onPad(InputAction::LookBehind) == Input(PadButton::A)
                && b.takenBy(InputAction::Jump, PadButton::RightClick).empty());
            b.reset();
            bool named = true;
            for (int i = 0; i < int(PadButton::Count); i++) named = named && nameOf(PadButton(i)).size() > 0;
            ck("every button has a name", named && nameOf(PadButton::StickRight) == "Stick right" && nameOf(Key::Space).size() > 0 && nameOf(Key::W) != "w");
            b.bind(InputAction::Jump, Device::Desk, Key::C);
            ck("a key that was taken swaps", desk(InputAction::Jump) == Input(Key::C) && desk(InputAction::Crouch) == Input(Key::Space));
            b.bind(InputAction::Jump, Device::Desk, Key::Escape);
            b.bind(InputAction::Jump, Device::Desk, PadButton::Y);
            ck("not Escape, nor a button of the other device", desk(InputAction::Jump) == Input(Key::C));
            b.bind(InputAction::MoveLeft, Device::Pad, PadButton::Y);
            ck("sticks stay sticks", onPad(InputAction::MoveLeft) == Input());
            b.bind(InputAction::Interact, Device::Desk, sf::Mouse::Button::Extra1);
            b.clear(InputAction::ToggleHeadlight, Device::Pad);
            b.feel = {.mouse = 1.7f, .stick = .5f, .flipsLook = true, .pullsUp = false, .orbits = false, .leftTurns = false};
            b.save();

            Bindings other;
            other.load(path);
            bool same = true;
            for (std::size_t i = 0; i < b.controls().size(); i++) same = same && b.controls()[i].desk == other.controls()[i].desk && b.controls()[i].pad == other.controls()[i].pad;
            ck("comes back as it was saved", same && other.feel.mouse == 1.7f && other.feel.stick == .5f && other.feel.flipsLook && !other.feel.flipsFlying && !other.feel.orbits && !other.feel.leftTurns && !other.feel.pullsUp);

            const auto broken = [&](const char* text)
            {
                std::ofstream(path) << text;
                Bindings fresh, standard;
                fresh.load(path);
                bool usual = fresh.feel.mouse == 1;
                for (std::size_t i = 0; i < fresh.controls().size(); i++) usual = usual && fresh.controls()[i].desk == standard.controls()[i].desk;
                return usual;
            };
            ck("a broken file changes nothing", broken("{ nonsense") && broken("[]") && broken("{\"controls\":{\"JUMP\":{\"desk\":{\"key\":9999},\"pad\":null}},\"feel\":{}}") &&
                                                    broken("{\"controls\":{\"JUMP\":{\"desk\":{\"key\":5},\"pad\":{\"pad\":\"Z\"}}},\"feel\":{}}"));
            std::ofstream(path) << "{\"controls\":{\"JUMP\":{\"desk\":{\"key\":" << int(Key::W) << "},\"pad\":null},\"" << InputAction::MoveForward << "\":{\"desk\":{\"key\":" << int(Key::W) << "},\"pad\":null}},\"feel\":{\"mouse\":99}}";
            Bindings twice;
            twice.load(path);
            ck("a key given twice counts once, and speeds stay sensible", twice.actionOf(Key::W) == InputAction::MoveForward && twice.inputOf(InputAction::Jump, Device::Desk) == Input() && twice.feel.mouse == Bindings::FASTEST);

            // Saved before there was a rudder
            std::ofstream(path) << "{\"controls\":{\"JUMP\":{\"desk\":null,\"pad\":{\"pad\":\"LB\"}}},\"feel\":{}}";
            Bindings older;
            older.load(path);
            const bool keeps = older.inputOf(InputAction::Jump, Device::Pad) == Input(PadButton::LB);
            ck("something new does not take a button away", keeps && older.inputOf(InputAction::RudderLeft, Device::Pad) == Input() && older.inputOf(InputAction::RudderRight, Device::Pad) == Input(PadButton::RB));

            // Saved with the first layout: what the player never touched moves along, and what they chose stays
            std::ofstream(path) << "{\"controls\":{\"INTERACT\":{\"desk\":null,\"pad\":{\"pad\":\"X\"}},\"SWITCH_VIEW\":{\"desk\":null,\"pad\":{\"pad\":\"Y\"}},\"OPTIONS\":{\"desk\":null,\"pad\":{\"pad\":\"View\"}},"
                                   "\"TOGGLE_MAP\":{\"desk\":null,\"pad\":{\"pad\":\"Left stick click\"}},\"CROUCH\":{\"desk\":null,\"pad\":{\"pad\":\"LB\"}}},\"feel\":{\"flipsFlying\":true}}";
            Bindings first;
            first.load(path);
            const auto now = [&](std::string_view action) { return first.inputOf(action, Device::Pad); };
            ck("an older file gets the new buttons", now(InputAction::Interact) == Input(PadButton::Y) && now(InputAction::SwitchView) == Input(PadButton::X) && now(InputAction::ToggleMap) == Input(PadButton::View)
                && now(InputAction::Options) == Input() && now(InputAction::KeepRunning) == Input(PadButton::LeftClick) && now(InputAction::Special) == Input(PadButton::X));
            ck("but keeps what the player chose", now(InputAction::Crouch) == Input(PadButton::LB) && now(InputAction::NextCharacter) == Input() && now(InputAction::RudderLeft) == Input() && first.feel.flipsFlying && first.feel.orbits);
            first.bind(InputAction::Interact, Device::Pad, PadButton::X);
            first.save();
            Bindings second;
            second.load(path);
            ck("and nothing moves twice", second.inputOf(InputAction::Interact, Device::Pad) == Input(PadButton::X));

            b.reset();
            PadState p;
            p.set(PadButton::RB, true);
            ck("RB stands in for the trigger", b.pulled(InputAction::Sprint, p) == 1);
            ck("but not where it is the rudder", b.pulled(InputAction::Sprint, p, Place::Aeroplane) == 0 && b.pulled(InputAction::RudderRight, p, Place::Aeroplane) == 1);
            ck("nor on foot, where it is the special move", b.pulled(InputAction::Sprint, p, Place::Foot) == 0);
            b.bind(InputAction::SwitchView, Device::Pad, PadButton::RB);
            ck("until it does something else", b.pulled(InputAction::Sprint, p) == 0);
            p.gas = .4f;
            ck("a trigger is pulled bit by bit", b.pulled(InputAction::Sprint, p) == .4f);
            b.bind(InputAction::Jump, Device::Pad, PadButton::RightTrigger);
            ck("swapped, A is the throttle", onPad(InputAction::Sprint) == Input(PadButton::A) && b.pulled(InputAction::Jump, p) == .4f);
        }

        if (part == "menu")
        {
            // Over the main menu
            key(Key::Escape);
            auto menu = std::dynamic_pointer_cast<Scene_Menu>(g.currentScene());
            ck("Escape goes to the menu", menu != nullptr);
            key(Key::S), key(Key::Down), key(Key::Down), key(Key::Down), key(Key::Down), key(Key::Down);
            ck("S and the arrow go down", menu->m_selectedMenuIndex == 6);
            key(Key::Enter);
            ck("Enter opens the options", o.isOpen() && g.currentScene() == menu);
            g.snap("options_menu");
            const std::size_t first = o.m_row;
            key(Key::Down);
            ck("down goes down in the options, not in the menu", o.m_row == first + 1 && menu->m_selectedMenuIndex == 6);
            key(Key::Escape);
            ck("Escape closes only the options", !o.isOpen() && !g.m_isPaused && g.isRunning() && g.currentScene() == menu);
            tap(PadButton::Menu);
            ck("back to the game", g.currentScene() == c);

            // Over the game
            c->becomeCharacter(0);
            g.wait(1.5f);
            in.forward = true;
            g.handle(Key::P, true), g.handle(Key::P, false);
            g.run(1);
            ck("P pauses the game", o.isOpen() && !g.isMouseCaptured());
            ck("and lets go of the keys", !in.forward);
            const auto still = E.getTransform(c->m_played->m_character).pos;
            const double hour = c->m_gameTimeOfDay;
            pad.left = {0, -1}, g.wait(.4f), pad = {};
            ck("nothing moves meanwhile", E.getTransform(c->m_played->m_character).pos == still && c->m_gameTimeOfDay == hour);
            g.run(2);
            g.snap("options_game");

            // The keyboard
            ck("finds Jump", go("Jump"));
            key(Key::Enter);
            ck("asks for a key", o.m_captures);
            g.snap("options_press");
            tap(PadButton::Y);
            ck("not for a button", o.m_captures && desk(InputAction::Jump) == Input(Key::Space));
            key(Key::Unknown);
            ck("nor a key without a name", o.m_captures);
            key(Key::Escape);
            ck("Escape leaves it alone", !o.m_captures && o.isOpen() && desk(InputAction::Jump) == Input(Key::Space));
            key(Key::Enter), key(Key::J);
            ck("J jumps now", desk(InputAction::Jump) == Input(Key::J) && b.actionOf(Key::Space).empty());
            key(Key::Enter), key(Key::E);
            ck("a taken key asks first", o.m_wanted && desk(InputAction::Jump) == Input(Key::J));
            g.snap("options_swap");
            key(Key::Escape);
            ck("no", o.isOpen() && !o.m_wanted && desk(InputAction::Jump) == Input(Key::J));
            key(Key::Enter), key(Key::E), key(Key::Enter);
            ck("yes swaps", desk(InputAction::Jump) == Input(Key::E) && desk(InputAction::Interact) == Input(Key::J));
            key(Key::Enter), key(Key::F12);
            ck("F12 stays where it is", !o.m_captures && !o.m_notice.empty() && desk(InputAction::Jump) == Input(Key::E));
            key(Key::Enter), key(sf::Mouse::Button::Extra1);
            ck("a mouse button will do", desk(InputAction::Jump) == Input(sf::Mouse::Button::Extra1));

            // The controller
            go("Switch view");
            tap(PadButton::StickRight);
            tap(PadButton::A);
            ck("A asks for a button", o.m_captures && o.m_column == Device::Pad);
            tap(PadButton::LB);
            ck("LB is the rudder, so it asks first", o.m_wanted && onPad(InputAction::SwitchView) == Input(PadButton::X));
            tap(PadButton::A);
            ck("LB switches the view now", onPad(InputAction::SwitchView) == Input(PadButton::LB) && onPad(InputAction::RudderLeft) == Input(PadButton::X));
            tap(PadButton::X);
            ck("X clears it", onPad(InputAction::SwitchView) == Input());
            go("Forward");
            tap(PadButton::A);
            ck("a stick cannot be changed", !o.m_captures && !o.m_notice.empty());
            const std::size_t before = o.m_row;
            pad.set(PadButton::PadDown, true), g.wait(.9f), pad = {}, g.run(2);
            ck("held down it runs on", o.m_row >= before + 3);

            // The mouse
            const auto click = [&](std::string_view label, int column, float share = .5f)
            {
                const auto r = o.cellRect(rowOf(label), column);
                const sf::Vector2i at(r.position + sf::Vector2f(r.size.x * share, r.size.y * .5f));
                o.point(sf::Vector2f(at));
                g.handle(sf::Mouse::Button::Left, true, at), g.handle(sf::Mouse::Button::Left, false, at);
                g.run(1);
            };
            click("Headlamp", 0);
            ck("a click asks for a key", o.m_captures && o.m_rows[o.m_row].label == "Headlamp" && o.m_column == Device::Desk);
            key(Key::L);
            ck("L is the headlamp", desk(InputAction::ToggleHeadlight) == Input(Key::L));
            const auto tabAt = o.tabRect(1).getCenter();
            g.handle(sf::Mouse::Button::Left, true, sf::Vector2i(tabAt)), g.handle(sf::Mouse::Button::Left, false, sf::Vector2i(tabAt)), g.run(2);
            ck("a click shows the other tab", o.m_tab == 1 && rowOf("Mouse speed") < 99);
            g.snap("options_feel");
            click("Mouse speed", 0, 1);
            ck("a click along the bar", b.feel.mouse == Bindings::FASTEST);
            click("Mouse speed", 0, .285f);
            ck("and back", std::abs(b.feel.mouse - 1) < .001f);
            click("Reverse up and down", 0);
            ck("a click reverses", b.feel.flipsLook);
            key(sf::Mouse::Button::Left);
            ck("a click beside it does nothing", o.isOpen() && b.feel.flipsLook);
            Bindings saved;
            saved.load(path);
            ck("all of it is saved", saved.inputOf(InputAction::ToggleHeadlight, Device::Desk) == Input(Key::L) && saved.feel.flipsLook);

            // Back in the game
            key(Key::P);
            ck("P closes it", !o.isOpen());
            g.run(2);
            ck("the game goes on, with the mouse", !g.m_isPaused && g.isMouseCaptured());
            const auto light = c->m_headlightState;
            key(Key::H);
            ck("H does nothing now", c->m_headlightState == light);
            key(Key::L);
            ck("L does", c->m_headlightState != light);
            g.handle(sf::Mouse::Button::Extra1, true), g.run(1);
            ck("the mouse jumps", in.jump);
            g.handle(sf::Mouse::Button::Extra1, false);
            ck("and lets go", !in.jump);

            tap(PadButton::View);
            ck("View is the map", c->m_isMapLarge && !o.isOpen());
            key(Key::P);
            ck("P opens it again", o.isOpen());
            ck("on the first tab", o.m_tab == 0);
            go("Reset the controls"), tap(PadButton::A), tap(PadButton::RB), go("Reset the feel"), tap(PadButton::A);
            ck("reset", desk(InputAction::Jump) == Input(Key::Space) && onPad(InputAction::SwitchView) == Input(PadButton::X) && !b.feel.flipsLook);
            tap(PadButton::B);
            ck("B closes it without crouching", !o.isOpen() && !in.crouch);
        }

        if (part == "feel")
        {
            c->leaveCharacter();
            g.wait(1);
            const auto look = [&] { return player.orientation() * glm::vec3(0, 0, -1); };
            const auto turned = [&](float x, float y)
            {
                const glm::vec3 was = look();
                in.mouseDelta = {x, y};
                g.run(1);
                return glm::vec2(Heading::angleTo(glm::normalize(glm::vec2(was.x, was.z)), glm::normalize(glm::vec2(look().x, look().z))), look().y - was.y);
            };
            const float once = turned(100, 0).x;
            b.feel.mouse = 2;
            ck("twice the speed turns twice as far", std::abs(once - .2f) < .01f && std::abs(turned(100, 0).x - .4f) < .01f);
            b.feel.mouse = 1;
            ck("pulling back looks down", turned(0, 50).y < -.05f);
            b.feel.flipsLook = true;
            ck("and up when reversed", turned(0, 50).y > .05f);
            b.feel.flipsLook = false;
            in.mouseDelta = {0, 10}, in.look = {1, 1};
            const auto usual = c->looked(in, .1f, true);
            b.feel.flipsFlying = true;
            const auto flown = c->looked(in, .1f, true), walked = c->looked(in, .1f, false);
            ck("flying reverses by itself", std::abs(flown.y + usual.y) < .001f && std::abs(walked.y - usual.y) < .001f && flown.x == usual.x);
            in.mouseDelta = {}, b.feel.stick = 2;
            ck("the stick has its own speed", std::abs(c->looked(in, .1f).x - 100) < .1f);
            in = CInput();
            g.run(2);

            // A gentle pull of the trigger must not become a full one
            b.reset();
            pad.brake = .6f, pad.set(PadButton::LeftTrigger, true), g.run(3);
            ck("the brake is pulled bit by bit", !in.brake && std::abs(in.pedals + .6f) < .01f);
            pad = {}, g.run(2);
            b.bind(InputAction::Brake, Device::Desk, Key::B);
            g.handle(Key::B, true);
            ck("and with a key fully", in.brake);
            g.handle(Key::B, false);
            ck("until it is let go", !in.brake);
        }
        ck("no OpenGL errors", glErrs == 0);
    }
    std::filesystem::remove(path);
    printf("%d failed\n", failures);
    return failures != 0;
}
