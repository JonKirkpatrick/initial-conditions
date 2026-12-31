/**
 * @file FiresAndFireflies.cpp
 * @brief The campfire near the start burns, warms what is around it and keeps everyone out, and fireflies come out at night.
 */

#include "Harness.h"

const sf::Vector2u testWindow{960, 540};

int main()
{
    TestGame g;
    auto c = g.camp;
    auto& E = c->m_entityManager;
    c->m_weather.changesByItself = false;
    c->m_windSpeed = 1;
    c->m_cloudCover = .2f;
    auto& me = E.getTransform(c->m_player);
    if (c->m_played->m_playsCharacter) c->leaveCharacter();

    // The level of the tests starts elsewhere
    const auto props = c->m_placedProps->groups().size();
    const PlacedProps::PropGroup* group = nullptr;
    for (auto& candidate : c->m_placedProps->groups())
        if (candidate.model == Assets::Instance().getModel("Campfire")) group = &candidate;
    ck("the level has a campfire", props > 0 && group && (!group->placed.empty() || !group->waiting.empty()));
    if (failures) return 1;
    const sf::Vector2f spot = group->waiting.empty() ? sf::Vector2f(group->placed[0].positionAndScale.x, group->placed[0].positionAndScale.z) : group->waiting[0].position;
    const auto stand = [&](glm::vec2 from, glm::vec2 ahead, float tilt = -.12f) {
        me.pos = {from.x, c->heightAt(from.x, from.y), from.y};
        me.velocity = {};
        me.setOrientation(Heading::facing(ahead) * glm::angleAxis(tilt, glm::vec3(1, 0, 0)));
    };
    const glm::vec2 at(spot.x, spot.y);
    for (int i = 0; i < 40 && c->m_firesAndFireflies->fires().empty(); ++i) stand(at + glm::vec2(0, 6), {0, -1}), g.wait(.25f);
    ck("and it burns", c->m_firesAndFireflies->fires().size() == 1);
    if (failures) return 1;
    g.wait(2);

    // Neither what was placed by hand nor what grew by itself
    float closest = 1e9f;
    const auto measure = [&](const glm::vec4& place) { closest = std::min(closest, glm::distance(glm::vec2(place.x, place.z), at)); };
    for (auto& other : c->m_placedProps->groups())
        if (other.model != Assets::Instance().getModel("Campfire"))
            for (auto& prop : other.placed) measure(prop.positionAndScale);
    if (c->m_wildPlants)
        for (auto* cells : {&c->m_wildPlants->m_plants, &c->m_wildPlants->m_trees, &c->m_wildPlants->m_rocks})
            for (auto& [key, cell] : *cells)
                for (auto& plant : cell.plants) measure(plant.instance.positionAndScale);
    printf("  the nearest plant or prop is %.1f m from the fire\n", closest);
    ck("nothing grows in the fire", closest > 1.5f);

    auto when = [&](double hour) {
        c->m_gameTimeOfDay = hour;
        c->updateAstronomySystem();
        c->updateShadowSun();
    };
    // The middle colour of a part of the picture, given in shares of it
    auto colour = [&](glm::vec2 from, glm::vec2 to) {
        g.run(2);
        const int x = from.x * testWindow.x, y = from.y * testWindow.y, w = (to.x - from.x) * testWindow.x, h = (to.y - from.y) * testWindow.y;
        std::vector<unsigned char> p(w * h * 4);
        glReadBuffer(GL_FRONT);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(x, y, w, h, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
        glReadBuffer(GL_BACK);
        glm::vec3 sum(0);
        for (size_t i = 0; i < p.size(); i += 4) sum += glm::vec3(p[i], p[i + 1], p[i + 2]);
        return sum / float(w * h);
    };
    auto& all = *c->m_firesAndFireflies;
    c->m_headlightState = Scene_IC_Camp::HeadlightState::Off;

    for (auto [name, hour] : {std::pair("night", 23.5), {"day", 13.0}}) {
        when(hour);
        stand(at + glm::vec2(0, 6), {0, -1});
        g.wait(.3f);
        g.snap(std::string("campfire_") + name);
        const glm::vec3 lit = colour({.2f, .05f}, {.8f, .3f});
        auto fires = std::move(all.m_fires);
        auto model = std::move(Assets::Instance().m_modelMap["Campfire"]); // Or it would find them again
        const glm::vec3 dark = colour({.2f, .05f}, {.8f, .3f});
        ck("without a fire there is no light", all.lights().empty());
        Assets::Instance().m_modelMap["Campfire"] = std::move(model);
        all.m_fires = std::move(fires);
        printf("  the ground by %s: %.0f %.0f %.0f with the fire, %.0f %.0f %.0f without\n", name, lit.r, lit.g, lit.b, dark.r, dark.g, dark.b);
        if (hour > 20) ck("the ground is lit, and warmly", lit.r > dark.r + 15 && lit.r - dark.r > 1.5f * (lit.b - dark.b));
        else           ck("by day the light hardly shows", lit.r - dark.r < 40 && lit.r >= dark.r - 2);
    }
    g.run(2);
    ck("the flames are drawn", all.m_shining.size() > 20);

    // Whoever comes near
    c->becomeCharacter(0);
    g.run(2);
    auto& body = c->m_characters->m_physics.bodies()[E.getBall(c->m_played->m_character).body];
    body.position = body.previous = glm::dvec3(at.x + 1.6f, c->heightAt(at.x + 1.6f, at.y) + body.radius + .02, at.y);
    body.velocity = {};
    g.run(5);
    ck("a character throws a shadow in its light", !all.blockers().empty() && glm::distance(all.blockers()[0].centre, glm::vec3(body.position)) < .3f);
    float nearest = 1e9f;
    for (int i = 0; i < 150; ++i) {
        auto& b = c->m_characters->m_physics.bodies()[E.getBall(c->m_played->m_character).body];
        b.velocity.x = -3, b.asleep = false;
        g.run(1);
        nearest = std::min(nearest, glm::distance(glm::vec2(b.position.x, b.position.z), at));
    }
    printf("  a character gets within %.2f m of the middle of the fire\n", nearest);
    ck("nobody gets into the fire", nearest > .6f);
    c->leaveCharacter();

    // Fireflies
    when(13);
    g.wait(.3f);
    ck("no fireflies by day", all.fireflies().shining() == 0);
    when(23.5);
    stand(at + glm::vec2(-14, 20), {-.6f, .8f}, -.05f);
    int most = 0, still = 0;
    for (int i = 0; i < 60; ++i) g.run(1), most = std::max(most, all.fireflies().shining());
    g.snap("fireflies_night");
    printf("  %d fireflies live there, up to %d shine\n", all.fireflies().living(), most);
    ck("they come out at night", most > 5);
    std::vector<Glow> flies;
    all.fireflies().glow(flies);
    bool dry = true;
    for (const Glow& fly : flies) dry = dry && fly.place.y > c->heightAt(fly.place.x, fly.place.z) && fly.place.y > c->m_land->stillWaterAt(fly.place.x, fly.place.z);
    ck("over the land and the water, never in them", dry);
    c->m_windSpeed = 10;
    g.run(3);
    ck("and hide from a gale", all.fireflies().shining() == 0);
    c->m_windSpeed = 1;

    // Far out at sea nobody lives
    me.pos = {at.x - 500, 1, at.y - 60};
    for (int i = 0; i < 10; ++i) g.run(1);
    for (auto& fly : all.m_fireflies.m_flies)
        still += fly.lives.value_or(false) && c->heightAt(fly.home.x, fly.home.y) < c->m_land->stillWaterAt(fly.home.x, fly.home.y);
    ck("none have their home in the water", still == 0);

    // Leaving and coming back
    c->onPause();
    ck("the crackling stops with the game", !all.m_sound.m_loop || all.m_sound.m_loop->getStatus() != sf::Sound::Status::Playing);
    ck("there is a sound for it", all.m_sound.m_loop != nullptr);
    c->onResume();
    g.run(3);
    ck("no OpenGL errors", glErrs == 0);
    return failures != 0;
}
