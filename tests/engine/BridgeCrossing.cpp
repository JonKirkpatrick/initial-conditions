/**
 * @file BridgeCrossing.cpp
 * @brief Over and under the bridges of tests/bridges.json, which cross a corner of the harbour: on foot, rolling, driving, sailing and flying.
 *
 * The first argument is the part to run: walk with the number of a character, player, orbs, drive or under.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};
using Riding = Ride::Riding;

int main(int, char** arguments)
{
    const std::string part = arguments[1];
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& P = c->m_orbs->m_orbPhysics;
        auto& in = E.getInput(c->m_player);
        auto& player = E.getTransform(c->m_player);
        c->m_windSpeed = 4;

        const auto lines = loadBridges("bridges.json");
        ck("there are two bridges", lines.size() == 2);
        player.pos = {lines[0].from.x, 20, lines[0].from.y};
        c->m_placedProps->m_waitingBridges = lines;
        for (sf::Clock k; !c->m_placedProps->m_waitingBridges.empty() && k.getElapsedTime().asSeconds() < 20;) g.run(1), player.pos.y = 20;
        ck("both stand once their terrain has loaded", c->m_land->m_bridges.size() == 2);
        if (c->m_land->m_bridges.size() != 2) return 1;

        const auto spot = [&](const Bridge& b, float along, float across = 0) { return b.m_from + b.m_way * along + b.m_side * across; };
        const auto deck = [&](const Bridge& b, float along) { return b.heightBeside(spot(b, along)); };
        const auto wait = [&](float seconds, auto&& each) { for (sf::Clock k; k.getElapsedTime().asSeconds() < seconds;) g.run(1), each(); };
        const auto clearOrbs = [&]
        {
            for (auto& o : P.bodies())
                if (!c->isDirected(o.owner) && glm::distance(glm::vec2(o.position.x, o.position.z), spot(c->m_land->m_bridges[0], 80)) < 200) o.position.x += 400, o.position.y = c->heightAt(o.position.x, o.position.z) + o.radius + 1;
        };
        const auto camera = [&] { const auto p = E.getTransform(c->m_camera).pos; return glm::vec3(p.x, p.y, p.z); };
        const auto self = [&]() -> OrbBody& { return P.bodies()[E.getOrb(c->m_played->m_character).body]; };
        const auto putSelf = [&](const Bridge& b, float along, float across, glm::vec2 heading)
        {
            const glm::vec2 at = spot(b, along, across);
            player.pos = {at.x, deck(b, along), at.y};
            g.run(2);
            auto& o = self();
            o.position = {at.x, c->floorAt(at.x, deck(b, along) + 1, at.y) + o.radius + .05, at.y};
            o.velocity = {0, 0, 0};
            c->m_played->m_characterControl.reset(heading);
            c->m_played->m_followCamera.place(c->m_ride->characterSubject(), Heading::facing(heading));
        };

        // What it looks like, and how it fits the land
        for (const Bridge& b : c->m_land->m_bridges)
        {
            const float mid = b.length() / 2, bed = c->heightAt(spot(b, mid).x, spot(b, mid).y);
            float step = 0, poke = -9;
            for (const auto& [end, out] : {std::pair{0.f, -1.f}, std::pair{b.length(), 1.f}})
                for (float across : {-1.5f, 0.f, 1.5f})
                {
                    const glm::vec2 on = spot(b, end + out * 2.9f, across), off = spot(b, end + out * 3.3f, across);
                    step = std::max(step, b.deckAt(on)->height - c->heightAt(off.x, off.y));
                    for (float s = 0; s < 3; s += .25f) { const glm::vec2 p = spot(b, end + out * s, across); poke = std::max(poke, c->heightAt(p.x, p.y) - b.deckAt(p)->height); }
                }
            printf("  %.0f m long, %.1f m above the water in the middle, %.1f m deep there, step of %.2f m, land %.2f m above the ends\n",
                   b.length(), deck(b, mid) - Bridge::THICKNESS - c->m_seaLevel, c->m_seaLevel - bed, step, poke);
            ck("there is water below, and room for a boat", bed < c->m_seaLevel - 1 && deck(b, mid) - Bridge::THICKNESS > c->m_seaLevel + 3);
            ck("one can step onto it", step < .45f && poke < .05f);
        }
        const Bridge& A = c->m_land->m_bridges[0];
        const Bridge& B = c->m_land->m_bridges[1];

        if (part == "walk")
        {
            // The first one again at the end, but rolling. The one with the springy cap bounces across
            const int  kind = std::atoi(arguments[2]) % 3;
            const bool rolls = std::atoi(arguments[2]) == 3, bounces = kind == 1;
            {
                clearOrbs();
                c->becomeCharacter(kind);
                g.wait(.3f);
                putSelf(A, -8, 0, A.m_way);
                g.wait(.8f);
                in.forward = true, in.special = rolls || bounces;
                float lowest = 9, aside = 0, cameraLow = 9, jolt = 0, highest = 0;
                glm::vec3 last = camera();
                sf::Clock k;
                bool shot_ = false;
                while (A.locate({(float)self().position.x, (float)self().position.z}).x < A.length() + 5 && k.getElapsedTime().asSeconds() < 40)
                {
                    g.run(1);
                    const auto& o = self();
                    const glm::vec2 at = A.locate({(float)o.position.x, (float)o.position.z});
                    if (at.x > 0 && at.x < A.length())
                    {
                        const float above = float(o.position.y) - o.radius - deck(A, at.x);
                        lowest = std::min(lowest, above), highest = std::max(highest, above), aside = std::max(aside, std::abs(at.y));
                        const auto eye = camera();
                        if (auto d = A.deckAt({eye.x, eye.z})) cameraLow = std::min(cameraLow, eye.y - d->height);
                        jolt = std::max(jolt, std::abs(eye.y - last.y) / std::max(c->m_orbs->m_orbPhysics.STEP, 1 / 60.f));
                        if (at.x > 20 && !shot_ && kind == 0 && !rolls) g.snap("bridge_walking"), shot_ = true;
                    }
                    last = camera();
                }
                in.forward = in.sprint = in.special = false;
                const float along = A.locate({(float)self().position.x, (float)self().position.z}).x;
                printf("  got to %.0f m of %.0f in %.0f s, %.2f to %.2f m above the deck, %.2f m aside, camera at least %.2f m above it\n", along, A.length(), k.getElapsedTime().asSeconds(), lowest, highest, aside, cameraLow);
                ck("crosses the bridge", along > A.length() + 4);
                ck("on the deck all the way", lowest > -.12f && highest < (bounces ? 8.5f : 2.5f) && aside < 1.8f);
                ck("the camera stays above the deck", cameraLow > .25f);

                // Leaning on the railing
                putSelf(A, 40, 0, A.m_side);
                g.wait(.5f);
                in.forward = true;
                float furthest = 0;
                wait(3, [&] { furthest = std::max(furthest, A.locate({(float)self().position.x, (float)self().position.z}).y); });
                in.forward = false;
                g.wait(.7f);
                const float above = float(self().position.y) - self().radius - deck(A, 40);
                printf("  against the railing: %.2f m aside, %.2f m above the deck\n", furthest, above);
                ck("the railing holds", furthest < 2.1f && above > -.1f);
                ck("the camera does not sink beside the bridge", camera().y > deck(A, 40) + .5f);
                if (kind == 0 && !rolls) g.snap("bridge_railing");
                // Standing still on the slope
                putSelf(A, 8, 0, A.m_way);
                g.wait(1);
                const auto stood = self().position;
                g.wait(2);
                ck("does not slide down the arch", glm::distance(stood, self().position) < .1);
            }

        }
        if (part == "player")
        {
            // In first person
            c->leaveCharacter();
            const glm::vec2 on = spot(A, -5);
            player.pos = {on.x, c->floorAt(on.x, 50, on.y), on.y};
            player.setOrientation(Heading::facing(A.m_way));
            g.wait(.5f);
            in.forward = in.sprint = true;
            float lowest = 9, aside = 0;
            sf::Clock k;
            while (A.locate({player.pos.x, player.pos.z}).x < A.length() + 4 && k.getElapsedTime().asSeconds() < 25)
            {
                g.run(1);
                const glm::vec2 at = A.locate({player.pos.x, player.pos.z});
                if (at.x > 0 && at.x < A.length()) lowest = std::min(lowest, player.pos.y - deck(A, at.x)), aside = std::max(aside, std::abs(at.y));
            }
            in.forward = in.sprint = false;
            printf("  the player got to %.0f m in %.0f s, at least %.2f m above the deck, %.2f m aside\n", A.locate({player.pos.x, player.pos.z}).x, k.getElapsedTime().asSeconds(), lowest, aside);
            ck("the player crosses in first person", A.locate({player.pos.x, player.pos.z}).x > A.length() + 3 && lowest > -.15f);
            const glm::vec2 below = spot(A, 22);
            float head = 0;
            player.pos = {below.x, deck(A, 22) - 3.2f, below.y}, player.velocity = {0, 6, 0};
            wait(1, [&] { head = std::max(head, player.pos.y + 1.7f); });
            printf("  from below their head gets to %.2f m under the deck\n", deck(A, 22) - head);
            ck("nobody jumps up through the deck", head < deck(A, 22) - .9f);
        }
        if (part == "orbs")
        {
            const glm::vec2 view = spot(A, 44);
            player.pos = {view.x, deck(A, 44), view.y};
            g.wait(2);
            std::vector<SoAEntityHandle> on, under;
            std::vector<int> bodies;
            for (int i = 0; i < (int)P.bodies().size(); i++) if (P.bodies()[i].radius < .8f && P.bodies()[i].radius > .15f) bodies.push_back(i);
            ck("there are orbs to try", bodies.size() > 24);
            for (int i = 0; i < 24 && i < (int)bodies.size(); i++)
            {
                auto& o = P.bodies()[bodies[i]];
                const bool top = i < 12;
                const float along = 12 + (i % 12) * 5.5f;
                const glm::vec2 at = spot(A, along, top ? (i % 3 - 1) * .8f : 0);
                o.position = {at.x, top ? deck(A, along) + 6 : deck(A, along) - Bridge::THICKNESS - o.radius - .6f, at.y}, o.previous = o.position;
                o.velocity = {0, top ? 0.f : 9.f, 0};
                o.asleep = false, o.holdsAttitude = false;
                E.getOrb(o.owner).trip = {};
                (top ? on : under).push_back(o.owner);
            }
            int fell = 0, through = 0;
            wait(2.5f, [&]
            {
                for (const auto e : under)
                    if (const int i = E.getOrb(e).body; i >= 0)
                        if (const auto d = A.deckAt({(float)P.bodies()[i].position.x, (float)P.bodies()[i].position.z})) through += P.bodies()[i].position.y > d->height;
                for (const auto e : on)
                    if (const int i = E.getOrb(e).body; i >= 0)
                        if (const auto d = A.deckAt({(float)P.bodies()[i].position.x, (float)P.bodies()[i].position.z})) fell += P.bodies()[i].position.y < d->height - .1f;
            });
            g.snap("bridge_orbs");
            ck("orbs dropped on the deck do not fall through", fell == 0);
            ck("orbs thrown up from below do not get through", through == 0);
            g.wait(12);
            int stay = 0;
            for (const auto e : on) { const auto& p = E.getTransform(e).pos; stay += p.y > c->m_seaLevel + 1; }
            printf("  %d of %d are still above the water after a while\n", stay, (int)on.size());
            ck("and find their way without leaping into the sea", stay >= 10);
        }
        if (part == "drive" || part == "under")
        {
            clearOrbs();
            for (const char* kind : {"Buggy", "Walker", "Watercraft", "Biplane"})
            {
                const bool isUnder = std::string(kind) == "Watercraft" || std::string(kind) == "Biplane";
                if (isUnder != (part == "under")) continue;
                const Bridge& b = std::string(kind) == "Walker" ? B : A;
                // Beside the bridge, where there is room, and then to where it is needed
                const glm::vec2 near = spot(A, -14);
                player.pos = {near.x, c->heightAt(near.x, near.y), near.y};
                g.wait(1);
                ck("there is room for one", c->m_vehicles->addVehicle(kind, near, b.m_way));
                const int which = (int)c->m_vehicles->m_vehicles.size() - 1;
                auto& parked = c->m_vehicles->m_vehicles[which];
                auto& v = *parked.vehicle;
                const Vehicle::World world{.height = [&](float x, float z) { return c->floorAt(x, 100, z); },
                                           .normal = [&](float x, float z) { return c->m_land->floorNormalAt(x, 100, z); },
                                           .seaLevel = c->m_seaLevel,
                                           .sea = [&](float x, float z) { const auto s = c->seaAt(x, z); return Vehicle::Sea{s.height, s.velocity}; }};
                const auto put = [&](glm::vec2 at, glm::vec2 heading)
                {
                    const glm::vec3 place(at.x, 0, at.y);
                    if (auto* it = dynamic_cast<Buggy*>(&v)) *it = Buggy(it->m_frame, place, heading, world);
                    if (auto* it = dynamic_cast<Walker*>(&v)) *it = Walker(it->m_frame, place, heading, world);
                    if (auto* it = dynamic_cast<Watercraft*>(&v)) *it = Watercraft(it->m_frame, place, heading, world);
                    if (auto* it = dynamic_cast<Biplane*>(&v)) *it = Biplane(it->m_frame, place, heading, world);
                    parked.isSolid = false;
                };
                c->becomeCharacter(which % 3);
                g.wait(.3f);
                // Sits down in it without the walk there

                {
                    const int body = E.getOrb(c->m_played->m_character).body;
                    if (body >= 0) c->m_orbs->removeOrbBody(body);
                    c->m_ride->m_ridden = which, c->m_ride->m_riding = Riding::Seated, c->m_ride->m_lookingTo = v.heading(), c->m_ride->m_lookingUp = 0;
                }
                if (!isUnder)
                {
                    put(spot(b, -7), b.m_way);
                    c->m_ride->m_lookingTo = b.m_way;
                    c->m_played->m_followCamera.style = 0;
                    if (c->m_ride->m_inCockpit > 0) g.act(InputAction::SwitchView);
                    g.wait(1.5f);
                    in.forward = true, in.sprint = true;
                    float lowest = 9, highest = -9, aside = 0, cameraLow = 9;
                    bool shown = false;
                    sf::Clock k;
                    const auto at = [&] { return b.locate({v.position().x, v.position().z}); };
                    while (at().x < b.length() + 5 && k.getElapsedTime().asSeconds() < 40)
                    {
                        // Keeps it straight, as a driver would
                        const float off = Heading::angleTo(v.heading(), glm::normalize(b.m_way * 8.f - b.m_side * at().y));
                        if (v.build().turnsToLook) c->m_ride->m_lookingTo = b.m_way;
                        else in.right = off > .04f, in.left = off < -.04f;
                        g.run(1);
                        if (at().x > 1 && at().x < b.length() - 1)
                        {
                            const float above = v.position().y - deck(b, at().x);
                            lowest = std::min(lowest, above), highest = std::max(highest, above), aside = std::max(aside, std::abs(at().y));
                            const auto eye = camera();
                            if (auto d = b.deckAt({eye.x, eye.z})) cameraLow = std::min(cameraLow, eye.y - d->height);
                        }
                        if (at().x > 30 && !shown) g.snap(std::string("bridge_") + kind), shown = true;
                    }
                    in.forward = in.sprint = in.left = in.right = false;
                    printf("  %s got to %.0f m in %.0f s, %.2f to %.2f m above the deck, %.2f m aside, camera %.2f m above it\n", kind, at().x, k.getElapsedTime().asSeconds(), lowest, highest, aside, cameraLow);
                    ck("crosses the bridge", at().x > b.length() + 4);
                    ck("on the deck", lowest > -.3f && highest < 1.2f && aside < 2);
                    ck("the camera stays above the deck", cameraLow > .25f);

                    // Into the railing, and then someone gets out on the bridge
                    put(spot(b, 40), glm::normalize(b.m_way + b.m_side));
                    c->m_ride->m_lookingTo = v.heading();
                    in.forward = true;
                    float furthest = 0;
                    wait(2.5f, [&] { furthest = std::max(furthest, std::abs(at().y)); });
                    in.forward = false;
                    printf("  against the railing %.2f m aside, %.2f m above the deck\n", furthest, v.position().y - deck(b, at().x));
                    ck("the railing holds", furthest < 2 && std::abs(v.position().y - deck(b, at().x)) < .4f);
                    put(spot(b, 44), b.m_way);
                    g.wait(1);
                    c->m_ride->m_riding = Riding::Seated;
                    g.act(InputAction::Interact), in.interact = false;
                    g.wait(3);
                    ck("one can get out on the bridge", c->m_ride->m_riding == Riding::No && E.getOrb(c->m_played->m_character).body >= 0);
                    if (E.getOrb(c->m_played->m_character).body >= 0)
                    {
                        const auto& o = self();
                        const float above = float(o.position.y) - o.radius - deck(b, b.locate({(float)o.position.x, (float)o.position.z}).x);
                        printf("  standing %.2f m above the deck\n", above);
                        ck("and stands on the deck", std::abs(above) < .25f);
                    }
                    g.wait(1);
                    ck("the vehicle stays there and is solid", parked.isSolid && std::abs(v.position().y - deck(b, at().x)) < .3f);
                    put(spot(A, -30), A.m_way);
                }
                else
                {
                    const auto top = [&] { return v.position().y + v.build().height; };
                    const glm::vec2 start = spot(A, 44, -28);
                    put(start, A.m_side);
                    if (auto* it = dynamic_cast<Biplane*>(&v))
                    {
                        // Just above the water, flat out
                        it->m_centre.y = c->m_seaLevel + 1.2f;
                        it->m_velocity = glm::vec3(A.m_side.x, 0, A.m_side.y) * 24.f, it->m_throttle = 1, it->m_sinceGround = 10;
                    }
                    c->m_ride->m_lookingTo = A.m_side, c->m_ride->m_lookingUp = 0;
                    c->m_played->m_followCamera.style = 0;
                    c->m_played->m_followCamera.place(c->m_ride->characterSubject(), Heading::facing(A.m_side));
                    in.forward = true;
                    bool hits = false, shown = false;
                    float cameraIn = 0, past = -28;
                    wait(std::string(kind) == "Biplane" ? 2.5f : 7, [&]
                    {
                        const glm::vec2 at = A.locate({v.position().x, v.position().z});
                        past = std::max(past, at.y);
                        if (std::abs(at.y) < 2.3f) hits |= top() > deck(A, at.x) - Bridge::THICKNESS;
                        if (at.y > -9 && !shown) g.snap(std::string("bridge_under_") + kind), shown = true;
                    });
                    in.forward = false;
                    printf("  %s got %.0f m past\n", kind, past);
                    ck("goes through underneath", past > 8 && !hits);

                    // Straight up from below
                    float peak = -99, throughTop = 0;
                    for (float along : {30.f, 44.f, 55.f})
                    {
                        put(spot(A, along), A.m_side);
                        const float under = deck(A, along) - Bridge::THICKNESS;
                        if (auto* it = dynamic_cast<Biplane*>(&v)) it->m_centre.y = c->m_seaLevel + .9f, it->m_velocity = {0, 12, 0};
                        if (auto* it = dynamic_cast<Watercraft*>(&v)) it->m_position.y = c->m_seaLevel + .2f, it->m_velocity = {0, 12, 0};
                        wait(1.2f, [&]
                        {
                            const glm::vec2 at = A.locate({v.position().x, v.position().z});
                            if (std::abs(at.y) < 2.2f) peak = std::max(peak, top() - under), throughTop += v.position().y > under;
                        });
                    }
                    printf("  thrown up from below, its top gets %.2f m past the underside\n", peak);
                    ck("does not come up through the deck", peak < .3f && throughTop == 0);

                    // Down from above, and it stays there
                    if (auto* it = dynamic_cast<Biplane*>(&v))
                    {
                        put(spot(A, 44), A.m_way);
                        it->m_centre.y += 5;
                        it->m_isResting = false;
                        c->m_ride->m_riding = Riding::Stopping;
                        float lowest = 9;
                        wait(4, [&] { const glm::vec2 at = A.locate({v.position().x, v.position().z}); if (std::abs(at.y) < 2.2f) lowest = std::min(lowest, v.position().y - deck(A, at.x)); });
                        printf("  dropped onto the deck: lowest %.2f m, %.1f m aside\n", lowest, A.locate({v.position().x, v.position().z}).y);
                        ck("lands on the deck", lowest > -.6f);
                        g.snap("bridge_landed");
                    }
                }
                c->m_ride->m_riding = Riding::No, c->m_ride->m_ridden = -1;
                c->m_ride->m_inCockpit = 0;
                c->becomeCharacter(0);
                g.wait(.2f);
            }
        }
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures != 0;
}
