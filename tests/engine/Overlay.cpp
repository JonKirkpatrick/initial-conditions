/**
 * @file Overlay.cpp
 * @brief The F12 overlay: every tab opens, its settings reach the game, and the cursor finds the right place on the land.
 */

#include "Harness.h"
#include "thirdparty/imgui/imgui.h"
#include "thirdparty/imgui/imgui_internal.h"

const sf::Vector2u testWindow{1280, 720};

int main()
{
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        g.wait(1);

        g.act(InputAction::ShowGui);
        g.run(3);
        ck("the overlay opens", c->m_showGUI && ImGui::FindWindowByName("Scene Properties##IC_Camp") != nullptr);
        auto& bars = ImGui::GetCurrentContext()->TabBars;
        ImGuiTabBar* bar = bars.GetMapSize() > 0 ? bars.TryGetMapData(0) : nullptr;
        ck("with its tabs", bar && bar->Tabs.Size == 8);
        if (!bar) return 1;

        const auto open = [&](const char* name)
        {
            for (auto& tab : bar->Tabs)
                if (std::string(ImGui::TabBarGetTabName(bar, &tab)) == name) bar->NextSelectedTabId = tab.ID;
            g.run(3);
        };
        // As if someone clicked on something in the open tab
        const auto click = [&](const char* label)
        {
            ImGui::ActivateItemByID(ImHashStr(label, 0, bar->VisibleTabId));
            g.run(3);
        };
        for (const char* name : {"Debug", "Character", "SSAO Debug", "Orb Physics", "Eyes", "Weather", "Entity Manager", "Time and Date"})
        {
            open(name);
            ImGuiTabItem* shown = ImGui::TabBarFindTabByID(bar, bar->VisibleTabId);
            ck((std::string("the tab opens: ") + name).c_str(), shown && std::string(ImGui::TabBarGetTabName(bar, shown)) == name && glErrs == 0);
            g.snap(std::string("overlay_") + name);
        }

        open("Debug");
        // The colours of the ground straight ahead, before any light falls on it
        E.getTransform(c->m_player).setRotation(-60, 0, 0);
        const auto ground = [&]
        {
            g.run(30);
            int wide = 0, high = 0;
            glBindTexture(GL_TEXTURE_2D, c->m_gBuffer->m_gAlbedoTex);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &wide);
            glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &high);
            std::vector<unsigned char> all(size_t(wide) * high * 4);
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, all.data());
            glBindTexture(GL_TEXTURE_2D, 0);
            return all;
        };
        const auto change = [](const std::vector<unsigned char>& one, const std::vector<unsigned char>& other) // Share of the pixels
        {
            int changed = 0;
            for (size_t i = 0; i < one.size(); i += 4) changed += std::abs(one[i] - other[i]) + std::abs(one[i + 1] - other[i + 1]) + std::abs(one[i + 2] - other[i + 2]) > 6;
            return changed / (one.size() / 4.0);
        };
        const bool wasOff = !c->m_overlay->m_drawHexGrid;
        const auto bare = ground(), again = ground();
        g.snap("hex_grid_off");
        click("Draw Hex Grid");
        const bool wentOn = c->m_overlay->m_drawHexGrid;
        const auto lined = ground();
        g.snap("hex_grid_on");
        click("Draw Hex Grid");
        ck("the hex grid goes on", wasOff && wentOn);
        ck("and off", !c->m_overlay->m_drawHexGrid);
        const auto back = ground();
        printf("  share of the ground that changes: %.4f by itself, %.4f with the grid, %.4f once that is off again\n", change(bare, again), change(bare, lined), change(bare, back));
        ck("it is on the ground only while it is on", change(bare, lined) > .01 && change(bare, again) < .002 && change(bare, back) < .002);
        E.getTransform(c->m_player).setRotation(10, 50, 0);
        click("Reset Orientation");
        ck("the player looks north again", E.getTransform(c->m_player).forward().z < -.99f);

        open("SSAO Debug");
        click("Show SSAO Blur");
        ck("shows the ambient occlusion", c->m_overlay->m_debugShowSSAOBlur);
        g.snap("overlay_ambient_occlusion");
        click("Show SSAO Blur");

        open("Orb Physics");
        const size_t before = c->m_orbs->m_orbPhysics.bodies().size();
        click("Drop 200 orbs ahead");
        g.wait(.5f);
        ck("drops orbs", c->m_orbs->m_orbPhysics.bodies().size() >= before + 190);

        open("Eyes");
        const bool reacted = c->m_orbs->m_orbsReact;
        click("React by themselves");
        ck("the orbs stop reacting", reacted && !c->m_orbs->m_orbsReact);

        open("Weather");
        click("Gale");
        ck("a gale comes up", c->m_weather.kind() == 5 && c->m_weather.isTurning());

        open("Character");
        click("Ojo");
        g.wait(.5f);
        ck("becomes a character", c->m_played->m_playsCharacter && Assets::Instance().getOrbFancyName(c->m_played->m_characterKind) == "Ojo");
        g.act(InputAction::SwitchView);
        g.act(InputAction::ShowGui);
        g.run(3);

        // The cursor. What it points at has to be on the land, and at the same pixel on the way back
        g.act(InputAction::ToggleCursor);
        E.getTransform(c->m_player).setRotation(-20, 0, 0);
        g.run(5);
        int found = 0, right = 0;
        for (const sf::Vector2i pixel : {sf::Vector2i(640, 600), {200, 650}, {1100, 650}, {640, 700}})
        {
            const sf::Vector3f place = c->screenToWorld(pixel);
            if (place.x == 0 && place.z == 0) continue;
            ++found;
            const glm::vec4 at = c->cameraMatrix() * glm::vec4(place.x, place.y, place.z, 1);
            const glm::vec2 back((at.x / at.w * .5f + .5f) * 1280, (.5f - at.y / at.w * .5f) * 720);
            const float off = glm::distance(back, glm::vec2(pixel.x, pixel.y)), above = place.y - c->heightAt(place.x, place.z);
            printf("  %d %d is at %.1f %.1f %.1f, %.2f m above the land, and back %.1f pixels off\n", pixel.x, pixel.y, place.x, place.y, place.z, above, off);
            right += off < 2 && std::abs(above) < .1f;
        }
        ck("the cursor finds the land", found == 4);
        ck("in the right place", right == 4);
        c->m_overlay->m_drawHexGrid = true;
        g.snap("overlay_cursor");
        g.act(InputAction::ToggleCursor);
        ck("without the cursor there is no place", c->screenToWorld({640, 600}) == sf::Vector3f(0, 0, 0));
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures ? 1 : 0;
}
