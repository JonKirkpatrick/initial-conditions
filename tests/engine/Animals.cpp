/**
 * @file Animals.cpp
 * @brief The animals in the real game: coming into the world, moving over the land, keeping apart, fleeing from the player, and their eyes.
 */

#include "Harness.h"

const sf::Vector2u testWindow{960, 540};

int main()
{
    TestGame g;
    auto c = g.camp;
    auto& E = c->m_entityManager;
    auto& H = *c->m_animals;
    if (c->m_played->m_playsCharacter) c->leaveCharacter();
    g.wait(1);

    ck("there are five kinds", H.kinds().size() == 5);
    for (const auto& kind : H.kinds())
    {
        const int parts = kind.hops ? int(Hare::PART_COUNT) : int(Quadruped::PART_COUNT);
        ck((kind.name + ": the model has every part").c_str(), std::ranges::count_if(kind.parts, [](int p) { return p >= 0; }) == parts);
        bool simpler = true;
        for (size_t i = 0; i < kind.parts.size(); ++i)
            if (kind.parts[i] >= 0)
            {
                const auto all = kind.model->levelOfNode(i, 0), far = kind.model->levelOfNode(i, 1);
                simpler &= far.count > 0 && far.count <= all.count && far.first != all.first;
            }
        ck("  each with a simpler version", simpler);
    }
    ck("none without a line in the level", H.all().empty());

    const glm::vec2 home(c->m_homeLocationXZ.x, c->m_homeLocationXZ.y);
    H.scatter("Hare", 12, home);
    g.run(3);
    bool dry = true, near = true;
    for (auto& r : H.all())
    {
        const auto at = r.animal->position();
        dry &= at.y > c->m_seaLevel + 0.9f;
        near &= glm::distance(Heading::flat(at), home) < 71;
    }
    ck("twelve settle around the start, on dry land", H.all().size() == 12 && dry && near);

    // Left alone
    auto& p = E.getTransform(c->m_player);
    const auto advance = [&](float seconds, auto each) { for (int i = 0; i < seconds * 60; ++i) c->updateAnimals(1 / 60.f), each(); };
    const auto start = p.pos;
    p.pos.x += 120; // Out of their sight, but near enough
    float under = 0, over = 0, went = 0;
    std::vector<glm::vec3> from;
    for (auto& r : H.all()) from.push_back(r.animal->position());
    advance(40, [&]
    {
        for (auto& r : H.all())
            for (const auto& paw : static_cast<Hare&>(*r.animal).m_paws)
            {
                const float up = paw.place.y - c->floorAt(paw.place.x, r.animal->position().y, paw.place.z);
                under = std::max(under, -up);
                if (paw.isDown) over = std::max(over, up);
            }
    });
    int moved = 0;
    for (size_t i = 0; i < from.size(); ++i) moved += glm::distance(from[i], H.all()[i].animal->position()) > 1;
    printf("  %d of 12 moved, feet %.3f m under and %.3f over the ground\n", moved, under, over);
    ck("most of them hop about", moved >= 8);
    ck("with their feet on the ground", under < 0.08f && over < 0.08f);

    // Big ones, herded together, do not walk through each other or through the ground
    H.all().clear();
    H.drop("Bison", 6, {p.pos.x, p.pos.z}, Heading::of(p.orientation()));
    H.drop("Deer", 6, {p.pos.x + 14, p.pos.z}, Heading::of(p.orientation()));
    const glm::vec2 meet = Heading::flat(H.all()[0].animal->position());
    float closest = 1e9f;
    under = 0;
    for (auto& r : H.all()) r.animal->habits.scares = r.animal->habits.notices = 0, r.animal->habits.roams = 1e6f;
    for (int i = 0; i < 4; ++i)
    {
        for (auto& r : H.all()) r.animal->goTo(meet + glm::vec2(i % 2 * 6, 0));
        advance(6, [&]
        {
            const auto& all = H.all();
            for (size_t a = 0; a < all.size(); ++a)
            {
                for (size_t b = 0; b < a; ++b)
                    closest = std::min(closest, glm::distance(Heading::flat(all[a].animal->position()), Heading::flat(all[b].animal->position()))
                                                    / (all[a].animal->radius() + all[b].animal->radius()));
                for (const auto& leg : static_cast<Quadruped&>(*all[a].animal).m_legs)
                    under = std::max(under, c->floorAt(leg.place.x, all[a].animal->position().y, leg.place.z) - leg.place.y);
            }
        });
    }
    printf("  as close as %.2f of their size, feet %.3f m under the ground\n", closest, under);
    ck("they keep apart", closest > 0.85f);
    ck("with their hooves on the ground", under < 0.08f);

    // The player walks up to some
    p.pos = start;
    H.all().clear();
    g.run(2);
    const glm::vec2 ahead = Heading::of(p.orientation());
    H.drop("Hare", 3, {p.pos.x, p.pos.z}, ahead);
    g.wait(1);
    int watching = 0;
    for (auto& r : H.all()) watching += r.animal->doing() == Animal::Doing::Watching && r.eyes.mood == EyeMood::Surprised;
    ck("they watch the player", watching == 3);
    ck("two eyes each", H.m_eyeInstances.count() == 6);
    g.snap("animals_watching");
    p.pos.x += ahead.x * 4;
    p.pos.z += ahead.y * 4;
    g.wait(1);
    int fleeing = 0;
    for (auto& r : H.all()) fleeing += r.animal->doing() == Animal::Doing::Fleeing && r.eyes.mood == EyeMood::Scared;
    ck("and run when they come close", fleeing == 3);
    g.snap("animals_fleeing");
    g.wait(9);
    closest = 1e9f;
    for (auto& r : H.all()) closest = std::min(closest, glm::distance(Heading::flat(r.animal->position()), {p.pos.x, p.pos.z}));
    printf("  the closest is %.0f m away\n", closest);
    ck("far enough", closest > 13);

    // Every kind comes, and shines its eyes in the light of the headlamp
    for (const auto& kind : H.kinds())
    {
        H.all().clear();
        H.drop(kind.name, 2, {p.pos.x, p.pos.z}, ahead);
        c->m_gameTimeOfDay = 0.5;
        for (auto& r : H.all()) r.animal->habits.scares = 0;
        g.wait(1);
        g.snap("animals_night_" + kind.name);
        ck((kind.name + " can be brought in").c_str(), H.all().size() == 2 && H.m_eyeInstances.count() == 4);
    }

    // A crowd, and nobody
    H.drop("Hare", 300, {p.pos.x, p.pos.z}, ahead);
    g.run(10);
    H.all().clear();
    g.run(3);
    ck("they can all go again", std::ranges::all_of(H.kinds(), [](const auto& k) { return k.distances.empty(); }) && H.m_eyeInstances.count() == 0);
    ck("no OpenGL errors", glErrs == 0);
    return failures != 0;
}
