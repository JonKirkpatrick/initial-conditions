/**
 * @file Map.cpp
 * @brief The small map: its two sizes, its light, its colours by day and by night, and what is on it.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};
using Light = Scene_IC_Camp::HeadlightState;

int main()
{
    {
        TestGame g;
        auto c = g.camp;
        auto& player = c->m_entityManager.getTransform(c->m_player);
        const Minimap& map = *c->m_minimap;
        const MapLook& look = map.m_look;
        c->m_weather.changesByItself = false, c->m_cloudCover = .2f;

        // Colours of the map and its frame, from 0 to 255, by pixels from the top left
        const auto pixels = [&]
        {
            std::vector<unsigned char> all(map.size().x * map.size().y * 4);
            glBindTexture(GL_TEXTURE_2D, map.texture());
            glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, all.data());
            glBindTexture(GL_TEXTURE_2D, 0);
            return [all = std::move(all), size = map.size()](glm::vec2 at)
            {
                const size_t i = 4 * ((size.y - 1 - size_t(at.y)) * size.x + size_t(at.x));
                return glm::vec4(all[i], all[i + 1], all[i + 2], all[i + 3]);
            };
        };
        const auto isLike = [](glm::vec4 pixel, glm::vec4 colour) { return glm::distance(glm::vec3(pixel), glm::vec3(colour) * 255.f) < 12; };
        const auto stand = [&](glm::vec2 at, glm::vec2 way, int frames)
        {
            for (int i = 0; i < frames || (i < 600 && !c->m_land->isLoaded(at.x, at.y)); i++)
                player.pos = {at.x, std::max(c->heightAt(at.x, at.y), 0.f) + 40, at.y}, player.velocity = {}, player.setOrientation(Heading::facing(way)), g.run(1);
        };
        const auto onMap = [&](glm::vec2 metres) { return map.m_margin + map.m_anchor + glm::vec2(metres.x, -metres.y) / map.m_scale; }; // To the right and ahead

        ck("directions have names", HUD::direction(0) == std::pair<std::string, int>("N", 0) && HUD::direction(-90).first == "W" && HUD::direction(359.7f) == std::pair<std::string, int>("N", 0)
           && HUD::direction(47).first == "NE" && HUD::direction(180).first == "S" && HUD::direction(-30).second == 330);

        // Over the sea, east of Signal Hill
        c->m_headlightState = Light::Off;
        const glm::vec2 sea(17000, 5000);
        stand(sea, {1, 0}, 30);
        ck("the sea is water", isLike(pixels()(onMap({60, 200})), look.day.parts[MapColours::Water]));
        ck("looking east is 90 degrees", std::abs(c->m_hudData.heading - 90) < .5f);

        // Where a road passes over another, off to one side of the arrow, with the bridge drawn like any road
        const auto& lines = c->m_land->ribbons().m_lines;
        glm::vec2 bridge(0), along(0, -1);
        float nearest = 1e9;
        for (const auto& line : lines)
            for (const auto& node : line.nodes)
            {
                const glm::vec2 at(node.at.x, node.at.z);
                if (const float away = glm::distance(at, {7414, 9049}); away < nearest && node.half > 4 && c->m_land->ribbons().topAt(at, node.at.y - 4)) nearest = away, bridge = at;
            }
        stand(bridge - glm::vec2(0, -150), along, 60);
        const auto at = pixels();
        const glm::vec4 road = at(onMap({0, 150}));
        ck("a bridge is on it", isLike(road, look.day.parts[MapColours::Street]) || isLike(road, look.day.parts[MapColours::Main]) || isLike(road, look.day.parts[MapColours::Highway]));

        // What covers the land, in its colour, a little away from roads and from other kinds
        int known = 0, right = 0;
        for (float x = -300; x <= 300; x += 25)
            for (float y = -150; y <= 300; y += 25)
            {
                const glm::vec2 place = bridge + glm::vec2(x, 150 - y);
                const auto cover = c->m_land->coverAt(place.x, place.y);
                bool isClear = c->m_land->ribbons().toEdge(place, 20) > 15 && c->heightAt(place.x, place.y) > c->m_land->stillWaterAt(place.x, place.y);
                for (const glm::vec2 off : {glm::vec2(9, 0), glm::vec2(-9, 0), glm::vec2(0, 9), glm::vec2(0, -9)}) isClear &= c->m_land->coverAt(place.x + off.x, place.y + off.y) == cover;
                if (!isClear || glm::length(glm::vec2(x, y)) < 90) continue;
                known++, right += isLike(at(onMap({x, y})), look.day.cover[cover]);
            }
        printf("  %d of %d places have the colour of what covers them\n", right, known);
        ck("the land has the colours of what covers it", known > 50 && right > .95f * known);

        // Its frame shows what the headlamp does
        const auto light = [&](Light state)
        {
            c->m_headlightState = state;
            g.wait(1);
            const glm::vec4 p = pixels()({map.size().x / 2, map.m_margin - 4.5f * map.m_pixel});
            return (p.r + p.g + p.b) / 3;
        };
        const float off = light(Light::Off);
        g.snap("map_off");
        const float automatic = light(Light::Auto);
        g.snap("map_automatic");
        const float on = light(Light::On);
        g.snap("map_on");
        printf("  the frame is %.0f, %.0f and %.0f bright\n", off, automatic, on);
        ck("dark when off, bright when on, and in between when automatic", off < 60 && automatic > off + 40 && on > automatic + 60);

        // Larger, and back
        const sf::Vector2u small = map.size();
        g.act(InputAction::ToggleMap), g.wait(.2f), g.snap("map_large");
        const sf::Vector2u large = map.size();
        ck("it gets larger", large.x > 1.8f * small.x && large.y > 1.8f * small.y && large.x < testWindow.x / 2);
        g.act(InputAction::ToggleMap), g.run(3);
        ck("and small again", map.size() == small);

        // Night
        ck("by day it is light", !c->isDark() && map.m_night < .01f);
        for (const Light state : {Light::Off, Light::On}) c->m_headlightState = state, ck("whatever the headlamp does", !c->isDark());
        c->m_headlightState = Light::Off;
        c->m_gameTimeOfDay = 1;
        g.wait(5);
        g.snap("map_night");
        ck("by night it is dark, also without the headlamp", c->isDark() && map.m_night > .99f);
        c->m_headlightState = Light::Auto;
        ck("and then the headlamp comes on by itself", c->shouldHeadlightsBeOn());

        ck("no OpenGL errors", glErrs == 0);
    }
    return failures != 0;
}
