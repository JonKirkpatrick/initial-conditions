/**
 * @file Hares.cpp
 * @brief The hares in the real game: coming into the world, hopping over the land, fleeing from the player, and their eyes.
 */

#include "Harness.h"

const sf::Vector2u testWindow{960, 540};

int main()
{
    TestGame g;
    auto c = g.camp;
    auto& E = c->m_entityManager;
    auto& H = *c->m_hares;
    if (c->m_played->m_playsCharacter) c->leaveCharacter();
    g.wait(1);

    const Model* model = Assets::Instance().getModel("Hare");
    ck("the model is there, with every part", model && H.m_parts.size() == model->nodes().size()
        && std::ranges::count_if(H.m_parts, [](int p) { return p >= 0; }) == Hare::PART_COUNT);
    bool simpler = true;
    for (size_t i = 0; i < H.m_parts.size(); ++i)
        if (H.m_parts[i] >= 0)
        {
            const auto all = model->levelOfNode(i, 0), far = model->levelOfNode(i, 1);
            simpler &= far.count > 0 && far.count <= all.count && far.first != all.first;
        }
    ck("each part has a simpler version", simpler);
    ck("none without a line in the level", H.all().empty());

    const glm::vec2 home(c->m_homeLocationXZ.x, c->m_homeLocationXZ.y);
    H.scatter(12, home);
    g.run(3);
    bool dry = true, near = true;
    for (auto& r : H.all())
    {
        const auto at = r.hare.position();
        dry &= at.y > c->m_seaLevel + 0.9f;
        near &= glm::distance(Heading::flat(at), home) < 71;
    }
    ck("twelve settle around the start, on dry land", H.all().size() == 12 && dry && near);

    // Left alone
    auto& p = E.getTransform(c->m_player);
    const auto advance = [&](float seconds, auto each) { for (int i = 0; i < seconds * 60; ++i) c->updateHares(1 / 60.f), each(); };
    const auto start = p.pos;
    p.pos.x += 120; // Out of their sight, but near enough
    float under = 0, over = 0, went = 0;
    std::vector<glm::vec3> from;
    for (auto& r : H.all()) from.push_back(r.hare.position());
    advance(40, [&]
    {
        for (auto& r : H.all())
            for (const auto& paw : r.hare.m_paws)
            {
                const float up = paw.place.y - c->floorAt(paw.place.x, r.hare.position().y, paw.place.z);
                under = std::max(under, -up);
                if (paw.isDown) over = std::max(over, up);
            }
    });
    int moved = 0;
    for (size_t i = 0; i < from.size(); ++i) moved += glm::distance(from[i], H.all()[i].hare.position()) > 1;
    printf("  %d of 12 moved, feet %.3f m under and %.3f over the ground\n", moved, under, over);
    ck("most of them hop about", moved >= 8);
    ck("with their feet on the ground", under < 0.08f && over < 0.08f);

    // The player walks up to some
    p.pos = start;
    H.all().clear();
    g.run(2);
    const glm::vec2 ahead = Heading::of(p.orientation());
    H.drop(3, {p.pos.x, p.pos.z}, ahead);
    g.wait(1);
    int watching = 0;
    for (auto& r : H.all()) watching += r.hare.doing() == Hare::Doing::Watching && r.eyes.mood == EyeMood::Surprised;
    ck("they watch the player", watching == 3);
    ck("two eyes each", H.m_eyeInstances.count() == 6);
    g.snap("hares_watching");
    p.pos.x += ahead.x * 4;
    p.pos.z += ahead.y * 4;
    g.wait(1);
    int fleeing = 0;
    for (auto& r : H.all()) fleeing += r.hare.doing() == Hare::Doing::Fleeing && r.eyes.mood == EyeMood::Scared;
    ck("and run when they come close", fleeing == 3);
    g.snap("hares_fleeing");
    g.wait(9);
    float closest = 1e9f;
    for (auto& r : H.all()) closest = std::min(closest, glm::distance(Heading::flat(r.hare.position()), {p.pos.x, p.pos.z}));
    printf("  the closest is %.0f m away\n", closest);
    ck("far enough", closest > 13);

    // In the light of the headlamp
    H.all().clear();
    H.drop(3, {p.pos.x, p.pos.z}, ahead);
    c->m_gameTimeOfDay = 0.5;
    g.wait(1.5f);
    g.snap("hares_night");

    // A crowd, and nobody
    H.drop(300, {p.pos.x, p.pos.z}, ahead);
    g.run(10);
    H.all().clear();
    g.run(3);
    ck("they can all go again", H.m_distances.empty() && H.m_eyeInstances.count() == 0);
    ck("no OpenGL errors", glErrs == 0);
    return failures != 0;
}
