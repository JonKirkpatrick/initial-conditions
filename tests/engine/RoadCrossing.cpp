/**
 * @file RoadCrossing.cpp
 * @brief The map's roads, where one passes over another: on foot and driving, over and under it, and with orbs on it.
 *
 * The first argument is the part to run: walk, over, under or orbs.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};
using Riding = Ride::Riding;

/// A stretch of the middle of a road
struct Path
{
    std::vector<glm::vec3> at;
    std::vector<float>     along{ 0 };

    void add(const glm::vec3& p)
    {
        if (!at.empty()) along.push_back(along.back() + glm::distance(glm::vec2(at.back().x, at.back().z), glm::vec2(p.x, p.z)));
        at.push_back(p);
    }
    float length() const { return along.back(); }
    glm::vec3 spot(float s) const
    {
        const size_t i = std::clamp<size_t>(std::ranges::upper_bound(along, s) - along.begin(), 1, at.size() - 1);
        return glm::mix(at[i - 1], at[i], std::clamp((s - along[i - 1]) / (along[i] - along[i - 1]), 0.f, 1.f));
    }
    glm::vec2 way(float s) const
    {
        const glm::vec3 a = spot(std::max(s - 1, 0.f)), b = spot(std::min(s + 1, length()));
        return glm::normalize(glm::vec2(b.x - a.x, b.z - a.z));
    }
    float nearest(glm::vec2 p) const ///< Metres along it.
    {
        float best = 1e9, result = 0;
        for (size_t i = 0; i + 1 < at.size(); i++)
        {
            const glm::vec2 a(at[i].x, at[i].z), w = glm::vec2(at[i + 1].x, at[i + 1].z) - a;
            const float t = std::clamp(glm::dot(p - a, w) / std::max(glm::dot(w, w), 1e-6f), 0.f, 1.f), d = glm::distance(p, a + w * t);
            if (d < best) best = d, result = glm::mix(along[i], along[i + 1], t);
        }
        return result;
    }
};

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
        const auto& R = c->m_land->ribbons();
        const auto flat = [](const glm::vec3& v) { return glm::vec2(v.x, v.z); };
        ck("the map has roads", R.m_lines.size() > 1000);
        ck("and none lies in two pieces where it is crowded", R.crowded() * 50 < R.junctions());

        // Where a road for cars passes over another, as near as possible to one that is known, with room on either side
        const glm::vec2 known(7414, 9049);
        constexpr float REACH = 45;
        Path over, under;
        float nearest = 1e9;
        for (const auto& line : R.m_lines)
            for (const auto& node : line.nodes)
            {
                const float away = glm::distance(flat(node.at), known);
                if (away > nearest || node.half < 4 || node.along < REACH || node.along > line.nodes.back().along - REACH) continue;
                const auto below = R.topAt(flat(node.at), node.at.y - 4);
                if (!below) continue;
                nearest = away, over = {};
                for (const auto& n : line.nodes) if (std::abs(n.along - node.along) <= REACH) over.add(n.at);
            }
        ck("one passes over another", nearest < 2000);
        if (nearest >= 2000) return 1;
        const float half = over.nearest(flat(over.spot(REACH)));
        const glm::vec3 middle = over.spot(half);
        nearest = 1e9;
        for (const auto& line : R.m_lines)
            for (const auto& node : line.nodes)
                if (const float away = glm::distance(flat(node.at), flat(middle)); away < nearest && node.at.y < middle.y - 4)
                {
                    nearest = away, under = {};
                    for (const auto& n : line.nodes) if (std::abs(n.along - node.along) <= REACH) under.add(n.at);
                }
        const auto isBuilt = [&] // With whatever is near
        {
            const glm::vec2 at = flat(middle) / RoadRibbons::CHUNK - .5f;
            return std::ranges::none_of(c->m_ribbons->m_waiting, [&](glm::ivec2 chunk) { return glm::all(glm::lessThanEqual(glm::abs(glm::vec2(chunk) - at), glm::vec2(1))); });
        };
        for (sf::Clock k; !isBuilt() && k.getElapsedTime().asSeconds() < 30;)
            player.pos = {middle.x, middle.y + 3, middle.z}, player.velocity = {}, g.run(1);
        ck("it stands once its terrain has loaded", isBuilt() && c->m_land->deckBelow(middle + glm::vec3(0, 1, 0)));

        const glm::vec3 below = under.spot(REACH); // On the ground, or it would not be the lower one
        ck("things are put down on a road that lies on the land", std::abs(c->m_land->groundAt(below.x, below.z) - below.y) < .1f && below.y > c->heightAt(below.x, below.z) + .2f);

        const auto camera = [&] { const auto p = E.getTransform(c->m_camera).pos; return glm::vec3(p.x, p.y, p.z); };
        const auto self = [&]() -> OrbBody& { return P.bodies()[E.getOrb(c->m_played->m_character).body]; };
        const auto topBelow = [&](const glm::vec3& p) { const auto top = R.topAt(flat(p), p.y + 1.5f); return top ? top->height : -1e6f; };
        for (auto& o : P.bodies()) // Out of the way
            if (!c->isDirected(o.owner) && glm::distance(glm::vec2(o.position.x, o.position.z), flat(middle)) < 150) o.position.x += 400, o.position.y = c->heightAt(o.position.x, o.position.z) + o.radius + 1;

        if (part == "walk")
        {
            c->becomeCharacter(0); // Who rolls
            g.wait(.3f);
            const glm::vec3 start = over.spot(1);
            player.pos = {start.x, start.y, start.z};
            g.run(2);
            self().position = {start.x, start.y + self().radius + .1, start.z}, self().velocity = {0, 0, 0};
            c->m_played->m_characterControl.reset(over.way(1));
            c->m_played->m_followCamera.place(c->m_ride->characterSubject(), Heading::facing(over.way(1)));
            g.wait(.6f);
            in.forward = in.special = true;
            const auto here = [&] { return glm::vec3(self().position); };
            const auto at = [&] { return over.nearest(flat(here())); };
            float lowest = 9, highest = -9, cameraLow = 9;
            bool shown = false;
            sf::Clock k;
            while (at() < over.length() - 1 && k.getElapsedTime().asSeconds() < 40)
            {
                c->m_played->m_characterControl.reset(glm::normalize(flat(over.spot(std::min(at() + 6, over.length()))) - flat(here())));
                g.run(1);
                const float above = here().y - self().radius - topBelow(here());
                lowest = std::min(lowest, above), highest = std::max(highest, above);
                if (const float top = topBelow(camera()); top > 0) cameraLow = std::min(cameraLow, camera().y - top);
                if (!shown && at() > half) g.snap("road_walk"), shown = true;
            }
            in.forward = in.special = false;
            printf("  got to %.0f m of %.0f in %.0f s, %.2f to %.2f m above the road, camera at least %.2f m\n", at(), over.length(), k.getElapsedTime().asSeconds(), lowest, highest, cameraLow);
            ck("walks across", at() >= over.length() - 1);
            ck("on the road all the way", lowest > -.15f && highest < 2.5f);
            ck("the camera stays above it", cameraLow > .25f);

            // Leaning on the railing
            const glm::vec3 on = over.spot(half);
            self().position = {on.x, on.y + self().radius + .1, on.z}, self().velocity = {0, 0, 0};
            c->m_played->m_characterControl.reset({-over.way(half).y, over.way(half).x});
            in.forward = true;
            g.wait(2.5f);
            in.forward = false;
            const float edge = R.toEdge(flat(here()), 8), above = here().y - self().radius - topBelow(here());
            printf("  against the railing: %.2f m from the edge, %.2f m above the road\n", -edge, above);
            ck("the railing holds", edge < 0 && above > -.15f && above < 1);
        }
        if (part == "over" || part == "under")
        {
            const Path& path = part == "over" ? over : under;
            const glm::vec3 start = path.spot(1);
            player.pos = {start.x, start.y + 1, start.z};
            g.wait(1);
            ck("there is room for a buggy", c->m_vehicles->addVehicle("Buggy", flat(start), path.way(1)));
            const int ridden = (int)c->m_vehicles->m_vehicles.size() - 1;
            auto& parked = c->m_vehicles->m_vehicles[ridden];
            auto& v = dynamic_cast<Buggy&>(*parked.vehicle);
            const auto stands = v.position();
            ck("it stands on top of what is there", std::abs(stands.y - c->m_land->groundAt(stands.x, stands.z)) < .1f);
            const float from = start.y + 1;
            const Vehicle::World world{.height = [&](float x, float z) { return c->floorAt(x, from, z); },
                                       .normal = [&](float x, float z) { return c->m_land->floorNormalAt(x, from, z); },
                                       .seaLevel = c->m_seaLevel,
                                       .sea = [&](float x, float z) { const auto s = c->seaAt(x, z); return Vehicle::Sea{s.height, s.velocity}; }};
            c->becomeCharacter(0);
            g.wait(.3f);
            if (const int body = E.getOrb(c->m_played->m_character).body; body >= 0) c->m_orbs->removeOrbBody(body);
            v = Buggy(v.m_frame, start, path.way(1), world);
            parked.isSolid = false;
            for (const auto id : parked.shapes) c->m_collision.m_props[id].bottom = c->m_collision.m_props[id].top = -9999; // Where it was parked
            c->m_ride->m_ridden = ridden, c->m_ride->m_riding = Riding::Seated, c->m_ride->m_lookingTo = path.way(1), c->m_ride->m_lookingUp = 0;
            g.wait(1);

            const auto at = [&] { return path.nearest(flat(v.position())); };
            float lowest = 9, highest = -9, room = 99, jolt = 0, climbed = v.velocity().y;
            bool shown = false;
            in.forward = true;
            for (sf::Clock k; at() < path.length() - 6 && k.getElapsedTime().asSeconds() < 30;)
            {
                const float off = Heading::angleTo(v.heading(), glm::normalize(flat(path.spot(std::min(at() + 8, path.length()))) - flat(v.position())));
                in.right = off > .04f, in.left = off < -.04f;
                g.run(1);
                const float above = v.position().y - topBelow(v.position());
                lowest = std::min(lowest, above), highest = std::max(highest, above);
                jolt = std::max(jolt, std::abs(v.velocity().y - climbed)), climbed = v.velocity().y;
                if (const float ceiling = c->m_land->ceilingAt(v.position()); ceiling < 1e6) room = std::min(room, ceiling - v.position().y - v.build().height);
                if (!shown && at() > path.length() / 2 - 12) g.snap("road_" + part), shown = true;
            }
            in.forward = in.left = in.right = false;
            printf("  the buggy got to %.0f m of %.0f, %.2f to %.2f m above the road, jolts of %.2f m/s, room above it %.1f m\n", at(), path.length(), lowest, highest, jolt, room);
            ck("the buggy drives along the road", at() >= path.length() - 6);
            ck("on its top, without a jolt", lowest > -.3f && highest < .4f && jolt < .8f);
            ck("with room below the other, if it passes one", part == "over" || (room > .5f && room < 20));
        }
        if (part == "orbs")
        {
            std::vector<SoAEntityHandle> on;
            for (int i = 0; i < (int)P.bodies().size() && on.size() < 12; i++)
            {
                auto& o = P.bodies()[i];
                if (o.radius > .8f || o.radius < .15f || c->isDirected(o.owner)) continue;
                const glm::vec3 at = over.spot(half - 6 + on.size());
                o.position = {at.x, at.y + 5, at.z}, o.previous = o.position, o.velocity = {0, 0, 0};
                o.asleep = false, o.holdsAttitude = false;
                E.getOrb(o.owner).trip = {};
                on.push_back(o.owner);
            }
            ck("there are orbs to try", on.size() == 12);
            int fell = 0, touched = 0;
            for (sf::Clock k; k.getElapsedTime().asSeconds() < 3;)
            {
                player.pos = {middle.x, middle.y + 2, middle.z}, player.velocity = {};
                g.run(1);
                for (const auto e : on)
                    if (const int i = E.getOrb(e).body; i >= 0)
                        if (const glm::vec3 at(P.bodies()[i].position); glm::distance(flat(at), flat(middle)) < 9)
                            fell += at.y < middle.y - 1.5f, touched += at.y < middle.y + 1.5f;
            }
            ck("orbs dropped on the road stay on it", fell == 0 && touched > 0);
        }
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures != 0;
}
