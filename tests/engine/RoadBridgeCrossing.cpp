/**
 * @file RoadBridgeCrossing.cpp
 * @brief Over and under bridges of the map's roads: on foot, driving, and with orbs on them.
 *
 * The first argument is the part to run: walk with the number of a bridge in the manifest, drive or orbs.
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
        const auto& lines = c->m_roadBridges->m_lines;
        ck("the map has bridges", lines.size() > 100);

        // Over a road: the ones on foot are given, and this one carries cars
        const size_t which = part == "walk" ? std::atoi(arguments[2]) : std::ranges::find(lines, "Old Pennywell Road", &RoadBridgeLine::name) - lines.begin();
        if (which >= lines.size()) return ck("the bridge is there", false), 1;
        const auto& points = lines[which].points;
        const glm::vec3 middle = points[points.size() / 2];
        const auto isBuilt = [&] { return !std::ranges::count(c->m_roadBridges->m_waiting, which); };
        for (sf::Clock k; !isBuilt() && k.getElapsedTime().asSeconds() < 30;) player.pos = {middle.x, middle.y + 3, middle.z}, player.velocity = {}, g.run(1);
        ck("it stands once its terrain has loaded", isBuilt());
        if (!isBuilt()) return 1;
        const RoadBridge b(lines, which, {[&](float x, float z) { return c->heightAt(x, z); }, [&](float x, float z) { return c->m_land->toRoad(x, z); }});

        const auto alongOf = [&](glm::vec2 p) { const auto n = b.nearestTo(p); return glm::mix(b.m_nodes[n.segment].along, b.m_nodes[n.segment + 1].along, n.share); };
        const auto spot = [&](float along)
        {
            for (size_t i = 0; i + 1 < b.m_nodes.size(); i++)
                if (b.m_nodes[i + 1].along >= along)
                    return glm::mix(b.m_nodes[i].at, b.m_nodes[i + 1].at, std::max((along - b.m_nodes[i].along) / (b.m_nodes[i + 1].along - b.m_nodes[i].along), 0.f));
            return b.m_nodes.back().at;
        };
        const auto flat = [](const glm::vec3& v) { return glm::vec2(v.x, v.z); };
        const auto wayAt = [&](float along) { return glm::normalize(flat(spot(along + 1)) - flat(spot(along - 1))); };
        const auto towards = [&](glm::vec2 from) { return glm::normalize(flat(spot(std::min(alongOf(from) + 5, b.length()))) + wayAt(b.length() - 1) * std::max(alongOf(from) + 5 - b.length(), 0.f) - from); };
        const auto camera = [&] { const auto p = E.getTransform(c->m_camera).pos; return glm::vec3(p.x, p.y, p.z); };
        const auto self = [&]() -> OrbBody& { return P.bodies()[E.getOrb(c->m_played->m_character).body]; };
        for (auto& o : P.bodies())
            if (!c->isDirected(o.owner) && glm::distance(glm::vec2(o.position.x, o.position.z), flat(middle)) < 150) o.position.x += 400, o.position.y = c->heightAt(o.position.x, o.position.z) + o.radius + 1;

        if (part == "walk")
        {
            c->becomeCharacter(1);
            g.wait(.3f);
            const glm::vec3 start = spot(1.5f);
            player.pos = {start.x, start.y, start.z};
            g.run(2);
            self().position = {start.x, start.y + self().radius + .1, start.z}, self().velocity = {0, 0, 0};
            c->m_played->m_characterControl.reset(wayAt(2));
            c->m_played->m_followCamera.place(c->m_ride->characterSubject(), Heading::facing(wayAt(2)));
            g.wait(.6f);
            in.forward = in.sprint = true;
            const auto here = [&] { return glm::vec2(self().position.x, self().position.z); };
            float lowest = 9, highest = -9, aside = 0, cameraLow = 9;
            bool shown = false;
            sf::Clock k;
            while (alongOf(here()) < b.length() - .5f && k.getElapsedTime().asSeconds() < 45)
            {
                c->m_played->m_characterControl.reset(towards(here()));
                g.run(1);
                if (const auto deck = b.deckAt(here()); deck && deck->height > c->heightAt(here().x, here().y))
                {
                    const float above = float(self().position.y) - self().radius - deck->height;
                    lowest = std::min(lowest, above), highest = std::max(highest, above);
                }
                aside = std::max(aside, b.nearestTo(here()).distance);
                const auto eye = camera();
                if (auto d = b.deckAt(flat(eye))) cameraLow = std::min(cameraLow, eye.y - d->height);
                if (!shown && alongOf(here()) > b.length() / 2) g.snap(std::string("road_bridge_walk_") + arguments[2]), shown = true;
            }
            in.forward = in.sprint = false;
            printf("  got to %.0f m of %.0f in %.0f s, %.2f to %.2f m above the deck, %.2f m aside, camera at least %.2f m above it\n",
                   alongOf(here()), b.length(), k.getElapsedTime().asSeconds(), lowest, highest, aside, cameraLow);
            ck("crosses the bridge", alongOf(here()) >= b.length() - .5f);
            ck("on the deck all the way", lowest > -.15f && highest < 2.5f && aside < b.m_halfWidth);
            ck("the camera stays above the deck", cameraLow > .25f);

            // Leaning on the railing
            const float half = b.length() / 2;
            const glm::vec3 on = spot(half);
            self().position = {on.x, on.y + self().radius + .1, on.z}, self().velocity = {0, 0, 0};
            c->m_played->m_characterControl.reset({-wayAt(half).y, wayAt(half).x});
            in.forward = true;
            float furthest = 0;
            for (sf::Clock t; t.getElapsedTime().asSeconds() < 2.5f;) g.run(1), furthest = std::max(furthest, b.nearestTo(here()).distance);
            in.forward = false;
            g.wait(.5f);
            const float above = float(self().position.y) - self().radius - b.heightBeside(here());
            printf("  against the railing: %.2f m aside, %.2f m above the deck\n", furthest, above);
            ck("the railing holds", furthest < b.m_halfWidth && above > -.15f);
        }
        if (part == "drive")
        {
            const glm::vec2 near = flat(b.m_nodes.front().at) - wayAt(1) * 12.f;
            player.pos = {near.x, c->heightAt(near.x, near.y), near.y};
            g.wait(1);
            ck("there is room for a buggy", c->m_vehicles->addVehicle("Buggy", near, wayAt(1)));
            const int ridden = (int)c->m_vehicles->m_vehicles.size() - 1;
            auto& parked = c->m_vehicles->m_vehicles[ridden];
            auto& v = dynamic_cast<Buggy&>(*parked.vehicle);
            float from = 1e6;
            const Vehicle::World world{.height = [&](float x, float z) { return c->floorAt(x, from, z); },
                                       .normal = [&](float x, float z) { return c->m_land->floorNormalAt(x, from, z); },
                                       .seaLevel = c->m_seaLevel,
                                       .sea = [&](float x, float z) { const auto s = c->seaAt(x, z); return Vehicle::Sea{s.height, s.velocity}; }};
            c->becomeCharacter(0);
            g.wait(.3f);
            if (const int body = E.getOrb(c->m_played->m_character).body; body >= 0) c->m_orbs->removeOrbBody(body);
            const auto here = [&] { return glm::vec2(v.position().x, v.position().z); };
            const auto put = [&](glm::vec3 at, glm::vec2 heading)
            {
                from = at.y + 1;
                v = Buggy(v.m_frame, at, heading, world);
                parked.isSolid = false;
                c->m_ride->m_ridden = ridden, c->m_ride->m_riding = Riding::Seated, c->m_ride->m_lookingTo = heading, c->m_ride->m_lookingUp = 0;
                g.wait(1);
            };
            const auto steer = [&](glm::vec2 way)
            {
                const float off = Heading::angleTo(v.heading(), way);
                in.right = off > .04f, in.left = off < -.04f;
                g.run(1);
            };

            put({near.x, c->heightAt(near.x, near.y), near.y}, wayAt(1));
            in.forward = true;
            float lowest = 9, highest = -9, aside = 0;
            bool shown = false;
            const glm::vec2 out = wayAt(b.length() - 1), end = flat(b.m_nodes.back().at);
            const auto past = [&] { return glm::dot(here() - end, out); };
            for (sf::Clock k; past() < 6 && k.getElapsedTime().asSeconds() < 40;)
            {
                steer(b.nearestTo(here()).isPast && past() < 0 ? glm::normalize(flat(spot(8)) - here()) : towards(here()));
                if (const auto deck = b.deckAt(here()))
                    lowest = std::min(lowest, v.position().y - deck->height), highest = std::max(highest, v.position().y - deck->height), aside = std::max(aside, b.nearestTo(here()).distance);
                if (!shown && alongOf(here()) > b.length() / 2) g.snap("road_bridge_buggy"), shown = true;
            }
            in.forward = in.left = in.right = false;
            printf("  the buggy got %.0f m past the end, %.2f to %.2f m above the deck, %.2f m aside\n", past(), lowest, highest, aside);
            ck("the buggy drives from the road over the bridge and on", past() >= 6);
            ck("on the deck, without a jolt at the ends", lowest > -.4f && highest < .6f);

            // Along the road below
            glm::vec2 cross{0}, way{0};
            float most = 0;
            for (float along = 8; along < b.length() - 8; along += 1)
            {
                const glm::vec2 p = flat(spot(along));
                if (c->m_land->toRoad(p.x, p.y) > -2 || spot(along).y - c->heightAt(p.x, p.y) < 4) continue;
                for (float angle = 0; angle < 180; angle += 5)
                {
                    const glm::vec2 w(std::cos(glm::radians(angle)), std::sin(glm::radians(angle)));
                    float on = 0;
                    for (float s = -30; s <= 30; s += 3) on += std::min(-c->m_land->toRoad(p.x + w.x * s, p.y + w.y * s), 3.f);
                    if (on > most) most = on, cross = p, way = w;
                }
            }
            ck("there is a road below", most > 20);
            const glm::vec2 before = cross - way * 25.f;
            put({before.x, c->heightAt(before.x, before.y), before.y}, way);
            in.forward = true;
            float room = 99;
            shown = false;
            for (sf::Clock k; glm::dot(here() - cross, way) < 18 && k.getElapsedTime().asSeconds() < 15;)
            {
                steer(glm::normalize(cross + way * (glm::dot(here() - cross, way) + 10) - here()));
                if (const auto deck = b.deckAt(here())) room = std::min(room, deck->height - b.thickness() - v.position().y - v.build().height);
                if (!shown && glm::dot(here() - cross, way) > -12) g.snap("road_bridge_below"), shown = true;
            }
            in.forward = in.left = in.right = false;
            printf("  below, it got to %.0f m past with %.1f m of room above it\n", glm::dot(here() - cross, way), room);
            ck("and along the road below it", glm::dot(here() - cross, way) >= 18 && room > 1 && room < 20);
        }
        if (part == "orbs")
        {
            std::vector<SoAEntityHandle> on;
            for (int i = 0; i < (int)P.bodies().size() && on.size() < 12; i++)
            {
                auto& o = P.bodies()[i];
                if (o.radius > .8f || o.radius < .15f || c->isDirected(o.owner)) continue;
                const glm::vec3 at = spot(b.length() * (.3f + .035f * on.size()));
                o.position = {at.x, at.y + 5, at.z}, o.previous = o.position, o.velocity = {0, 0, 0};
                o.asleep = false, o.holdsAttitude = false;
                E.getOrb(o.owner).trip = {};
                on.push_back(o.owner);
            }
            ck("there are orbs to try", on.size() == 12);
            int fell = 0;
            float touched = 0;
            for (sf::Clock k; k.getElapsedTime().asSeconds() < 3;)
            {
                player.pos = {middle.x, middle.y + 2, middle.z}, player.velocity = {};
                g.run(1);
                for (const auto e : on)
                    if (const int i = E.getOrb(e).body; i >= 0)
                        if (const auto d = b.deckAt({(float)P.bodies()[i].position.x, (float)P.bodies()[i].position.z}))
                            fell += P.bodies()[i].position.y < d->height - .1f, touched += P.bodies()[i].position.y < d->height + 1.5f;
            }
            ck("orbs dropped on the deck stay on it", fell == 0 && touched > 0);
        }
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures != 0;
}
