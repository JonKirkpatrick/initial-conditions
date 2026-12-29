/**
 * @file OnBoulders.cpp
 * @brief Glacial boulders in the real game: scattered with room around them, and good to jump on for every kind of traveller.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};

int main(int, char** arguments)
{
    const std::string part = arguments[1]; // "scattered", "jumping" or a kind of vehicle
    {
        TestGame g;
        auto  c  = g.camp;
        auto& E  = c->m_entityManager;
        auto& in = E.getInput(c->m_player);
        if (c->m_played->m_playsCharacter) c->leaveCharacter();
        c->m_plantSeed = 1497;
        g.run(3);
        ck("the land has boulders", c->m_wildPlants && !c->m_wildPlants->m_rocks.empty());
        if (!c->m_wildPlants) return 1;
        auto& wild = *c->m_wildPlants;

        size_t rocks = 0, low = 0;
        bool   dry = true, roomy = true, solid = true;
        const auto player = E.getTransform(c->m_player).pos;
        std::map<std::uint32_t, const WildPlants::Placed*> kinds;
        for (auto& [key, cell] : wild.m_rocks)
            for (auto& rock : cell.plants)
            {
                const auto& at    = rock.instance.positionAndScale;
                const Model& model = wild.m_kinds[rock.kind].model->model();
                rocks++;
                low += model.height() * at.w < 1.6f;
                dry &= at.y > c->m_seaLevel;
                solid &= !model.colliders().empty() && std::ranges::all_of(model.colliders(), [](auto& shape) { return !shape.hull.empty(); });
                const float away = glm::distance(glm::vec2(at.x, at.z), glm::vec2(player.x, player.z));
                if (away < 900 && model.height() * at.w > .7f && model.height() * at.w < 1.5f && c->normalAt(at.x, at.z).y > .985f) kinds.emplace(rock.kind, &rock);
                if (away > 600) continue;
                for (auto& [k, trees] : wild.m_trees)
                {
                    const glm::vec2 corner = glm::vec2(trees.at) * 128.f, p(at.x, at.z);
                    if (glm::distance(p, glm::clamp(p, corner, corner + 128.f)) > 6) continue;
                    for (auto& tree : trees.plants)
                        roomy &= glm::distance(p, {tree.instance.positionAndScale.x, tree.instance.positionAndScale.z}) > model.radius() * at.w;
                }
            }
        printf("  %zu boulders within 3 km, %zu of them low enough to jump on\n", rocks, low);
        ck("many, of all sizes", rocks > 1000 && low > rocks / 4 && low < rocks);
        ck("on dry land", dry);
        ck("no tree grows through one", roomy);
        ck("all of them have a true shape", solid);
        ck("there is a low one of most kinds nearby", kinds.size() >= 3);

        if (part == "scattered")
        {
            // The top as drawn, straight below a place
            const auto surface = [&](const WildPlants::Placed& rock, glm::vec2 at)
            {
                float best = -1e9f;
                for (auto& shape : wild.m_kinds[rock.kind].model->model().colliders())
                    for (size_t i = 0; i < shape.hull.size(); i += 3)
                    {
                        glm::vec3 p[3];
                        const auto& q = rock.instance.rotation;
                        for (int k = 0; k < 3; k++)
                        {
                            glm::vec3 v = shape.hull[i + k];
                            v.x *= rock.instance.stretchAndRise.x;
                            p[k] = glm::quat(q.w, q.x, q.y, q.z) * v * rock.instance.positionAndScale.w + glm::vec3(rock.instance.positionAndScale);
                        }
                        const glm::vec2 a(p[0].x, p[0].z), b = glm::vec2(p[1].x, p[1].z) - a, d = glm::vec2(p[2].x, p[2].z) - a, e = at - a;
                        const float area = b.x * d.y - b.y * d.x;
                        if (std::abs(area) < 1e-6f) continue;
                        const float s = (e.x * d.y - e.y * d.x) / area, t = (b.x * e.y - b.y * e.x) / area;
                        if (s >= 0 && t >= 0 && s + t <= 1) best = std::max(best, p[0].y + s * (p[1].y - p[0].y) + t * (p[2].y - p[0].y));
                    }
                return best;
            };

            auto& walker = E.getTransform(c->m_player);
            for (auto [kind, rock] : kinds)
            {
                const glm::vec3 at(rock->instance.positionAndScale);
                walker.pos = {at.x, at.y + 6, at.z}; // Only what is near is solid
                g.run(3);

                // The flattest part of its top
                glm::vec2 spot(at.x, at.z);
                float     flattest = 0;
                for (float x = -2; x <= 2; x += .1f) for (float z = -2; z <= 2; z += .1f)
                {
                    const auto top = c->m_collision.topAt({at.x + x, at.z + z}, 1e6f);
                    if (!top || top->height < at.y + .5f * wild.m_kinds[kind].model->model().height() * rock->instance.positionAndScale.w) continue;
                    const float score = top->normal.y - .02f * std::hypot(x, z);
                    if (score > flattest) flattest = score, spot = {at.x + x, at.z + z};
                }
                const float top = surface(*rock, spot);

                // On foot, without a character
                walker.pos = {spot.x, top + 2, spot.y};
                walker.velocity = {};
                g.wait(1);
                printf("  kind %u: top %.2f m above the ground, player %.3f m off it\n", kind, top - at.y, walker.pos.y - surface(*rock, {walker.pos.x, walker.pos.z}));
                ck("a player who lands on it stands on it", std::abs(walker.pos.y - surface(*rock, {walker.pos.x, walker.pos.z})) < .06f);
            }
        }
        else if (part == "jumping")
        {
            // As a character: jump up from beside it
            const auto rock = kinds.begin()->second;
            const glm::vec3 at(rock->instance.positionAndScale);
            c->becomeCharacter(0);
            g.wait(1);
            int  landed = 0, tries = 0;
            for (auto [kind, rock] : kinds)
            {
                const glm::vec3 at(rock->instance.positionAndScale);
                for (int way = 0; way < 8; way++) // With a run-up, and from right beside it
                {
                    const float angle = (way % 4) * 1.5708f + .4f;
                    const glm::vec2 out(std::cos(angle), std::sin(angle));
                    const float reach = wild.m_kinds[kind].model->model().radius() * rock->instance.positionAndScale.w + 1;
                    auto& orbs = c->m_orbs->m_orbPhysics;
                    const int index = E.getOrb(c->m_played->m_character).body;
                    auto& body = orbs.bodies()[index];
                    glm::vec2 from = glm::vec2(at.x, at.z) + out * reach;
                    const auto touches = [&](glm::vec2 spot)
                    {
                        bool any = false;
                        c->m_collision.forEachPropContact({spot.x, c->heightAt(spot.x, spot.y) + body.groundRadius, spot.y}, body.radius + .05f, [&](const glm::vec3&, float, float) { any = true; });
                        return any;
                    };
                    while (way >= 4 && glm::distance(from, glm::vec2(at.x, at.z)) > .3f && !touches(from)) from -= out * .05f;
                    if (way >= 4) from += out * .05f;
                    body.position = body.previous = glm::dvec3(from.x, c->heightAt(from.x, from.y) + body.groundRadius + .02, from.y);
                    body.velocity = {};
                    c->m_played->m_characterControl.reset(-out);
                    in = CInput();
                    g.wait(.4f);
                    in.forward = in.jump = true;
                    bool up = false;
                    for (sf::Clock clock; clock.getElapsedTime().asSeconds() < 1.6f && !up;)
                    {
                        g.run(1);
                        const auto& b = orbs.bodies()[E.getOrb(c->m_played->m_character).body];
                        const auto  top = c->m_collision.topAt({float(b.position.x), float(b.position.z)}, float(b.position.y));
                        // Slows down in time to come down on its middle, as anyone would
                        const glm::vec2 left(at.x - b.position.x, at.z - b.position.z);
                        const float     pace = -glm::dot(glm::vec2(b.velocity.x, b.velocity.z), out), ahead = -glm::dot(left, out);
                        in.forward  = ahead > pace * pace / (2 * c->m_played->m_characterControl.settings.airGrip);
                        in.backward = !in.forward && pace > .5f;
                        up = b.supported && top && top->height > c->heightAt(float(b.position.x), float(b.position.z)) + .3f;
                    }
                    in = CInput();
                    if (up)
                    {
                        g.wait(1);
                        const auto& b = orbs.bodies()[E.getOrb(c->m_played->m_character).body];
                        const float gap = float(b.position.y) - b.groundRadius - c->floorAt(float(b.position.x), float(b.position.y), float(b.position.z));
                        printf("  kind %u way %d: %.2f m up after a second, %.3f m above what is below it\n", kind, way, float(b.position.y) - b.groundRadius - at.y, gap);
                        if (landed == 0) g.snap("on_boulder");
                        // Between the halves of a split one it may stand over the crack
                        landed += b.supported && gap > -.1f && b.position.y > at.y + .3f;
                    }
                    tries++;
                }
            }
            printf("  %d of %d jumps ended on top\n", landed, tries);
            ck("a character can jump onto most of the low ones, from every side", landed >= tries * 3 / 4);

            // Holding still there, it stays
            {
                float X = 0, Z = 0, flattest = 0;
                for (float x = -2; x <= 2; x += .1f) for (float z = -2; z <= 2; z += .1f)
                    if (const auto top = c->m_collision.topAt({at.x + x, at.z + z}, 1e6f); top && top->height > at.y + .5f && top->normal.y - .02f * std::hypot(x, z) > flattest)
                        flattest = top->normal.y - .02f * std::hypot(x, z), X = at.x + x, Z = at.z + z;
                auto& body = c->m_orbs->m_orbPhysics.bodies()[E.getOrb(c->m_played->m_character).body];
                const float top = c->m_collision.topAt({X, Z}, 1e6f)->height;
                body.position = body.previous = glm::dvec3(X, top + 3, Z);
                body.velocity = {};
                g.wait(2);
                const glm::dvec3 before = c->m_orbs->m_orbPhysics.bodies()[E.getOrb(c->m_played->m_character).body].position;
                g.wait(4);
                const glm::dvec3 after = c->m_orbs->m_orbPhysics.bodies()[E.getOrb(c->m_played->m_character).body].position;
                printf("  in four seconds it moves %.4f m, %.2f m above the ground\n", glm::distance(before, after), after.y - at.y);
                ck("it stands there without sliding", glm::distance(before, after) < .05 && after.y > at.y + .5);
                g.snap("standing_on_boulder");
            }
        }
        else
        {
            // At full speed into the nearest boulders, small and large
            std::vector<glm::vec4> near;
            for (auto& [key, cell] : wild.m_rocks)
                for (auto& rock : cell.plants)
                    if (const auto& at = rock.instance.positionAndScale; glm::distance(glm::vec2(at.x, at.z), glm::vec2(player.x, player.z)) < 900 && c->normalAt(at.x, at.z).y > .97f)
                        near.push_back({at.x, at.y, at.z, wild.m_kinds[rock.kind].model->model().height() * at.w});
            std::ranges::sort(near, {}, [](auto& rock) { return rock.w; });
            c->becomeCharacter(0);
            g.wait(.5f);
            float highest = 0, fastest = 0, deepest = 0;
            int   sound = 0, met = 0, upright = 0;
            const int COUNT = 12;
            for (int i = 0; i < COUNT; i++)
            {
                const glm::vec4 rock = near[near.size() * (i + .5f) / COUNT];
                auto& body = c->m_orbs->m_orbPhysics.bodies()[E.getOrb(c->m_played->m_character).body];
                const glm::vec2 from(rock.x, rock.z + 9);
                body.position = body.previous = glm::dvec3(from.x + 3, c->heightAt(from.x + 3, from.y) + 1, from.y);
                body.velocity = {};
                g.run(3);
                if (!c->m_vehicles->addVehicle(part, from, {0, -1})) { printf("  no room\n"); continue; }
                auto& vehicle = *c->m_vehicles->m_vehicles.back().vehicle;
                const int body2 = E.getOrb(c->m_played->m_character).body;
                if (body2 >= 0) c->m_orbs->removeOrbBody(body2);
                c->m_ride->m_ridden = int(c->m_vehicles->m_vehicles.size()) - 1;
                c->m_ride->m_riding = Ride::Riding::Seated;
                const glm::vec2 way = glm::normalize(glm::vec2(rock.x, rock.z) - glm::vec2(vehicle.position().x, vehicle.position().z));
                in = CInput();
                in.forward = in.sprint = true;
                float nearest = 99, up = 0, most = 0, deep = 0;
                bool  whole = true;
                for (sf::Clock clock; clock.getElapsedTime().asSeconds() < 3;)
                {
                    c->m_ride->m_lookingTo = way;
                    g.run(1);
                    const glm::vec3 at = vehicle.position();
                    whole &= std::isfinite(at.x + at.y + at.z) && at.y > c->heightAt(at.x, at.z) - .5f;
                    nearest = std::min(nearest, glm::distance(glm::vec2(at.x, at.z), glm::vec2(rock.x, rock.z)));
                    up      = std::max(up, at.y - c->heightAt(at.x, at.z));
                    most    = std::max(most, vehicle.velocity().y);
                    // Its middle must never be inside the stone
                    if (const auto top = c->m_collision.topAt({at.x, at.z}, 1e6f)) deep = std::max(deep, top->height - at.y);
                }
                in = CInput();
                in.brake = true;
                g.wait(1);
                const float tilt = (vehicle.body().rotation * glm::vec3(0, 1, 0)).y;
                printf("  %.2f m high: gets %.2f m from its middle, %.2f m up, %.1f m/s upwards, %.2f m into it, stands at %.2f\n", rock.w, nearest, up, most, deep, tilt);
                highest = std::max(highest, up), fastest = std::max(fastest, most), deepest = std::max(deepest, deep);
                sound += whole;
                met += nearest < 4;
                upright += tilt > .7f;
                if (i == 3 || i == 8) g.snap("boulder_" + part + std::to_string(i));
                in = CInput();
                c->m_ride->m_riding = Ride::Riding::No;
                c->becomeCharacter(0);
                g.run(3);
            }
            ck("it meets them", met >= COUNT * 3 / 4);
            ck("it stays above the ground", sound == COUNT);
            ck("it is not thrown high into the air", highest < 3.5f && fastest < 9);
            ck("it never ends up inside one", deepest < .75f);
            ck("and stays on its feet", upright >= COUNT - 1);
        }
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures != 0;
}
