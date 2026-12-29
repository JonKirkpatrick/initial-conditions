/**
 * @file OrbsAtSea.cpp
 * @brief Fliers get out of the water. Others swim when called or shoved in.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1920, 1080};

int main(int argc, char** argv)
{
    const std::string tag = argc > 1 ? argv[1] : "";
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& t = E.getTransform(c->m_player);
        auto wait = [&](float s)
        {
            g.wait(s);
        };

        wait(1.5);
        auto& cam = E.getTransform(c->m_camera);
        auto& cd = E.getCamera(c->m_camera);
        float home_lat = c->m_latitude, home_lon = c->m_longitude;
        printf("  home %.3f %.3f\n", home_lat, home_lon);
        auto when = [&](int y, int m, int d, double h)
        {
            c->m_gameYear = y;
            c->m_gameMonth = m;
            c->m_gameDayOfMonth = d;
            c->m_gameTimeOfDay = h;
            c->updateAstronomySystem();
            c->updateShadowSun();
        };
        auto look = [&](glm::vec3 d, float fov)
        {
            cd.fovY = glm::radians(fov);
            t.velocity = {};
            t.setRotation(glm::degrees(std::asin(d.y)), glm::degrees(std::atan2(-d.x, -d.z)), 0);
            g.run(2);
            c->updateAstronomySystem();
            c->sRender();
        };

        GLuint q;
        glGenQueries(1, &q);
        auto dir = [](float az, float up)
        {
            az = glm::radians(az);
            up = glm::radians(up);
            return glm::vec3(std::sin(az) * std::cos(up), std::sin(up), -std::cos(az) * std::cos(up));
        };

        auto cover = [&](float x)
        {
            c->m_cloudCover = x;
        };
        c->m_windSpeed = 2;
        std::vector<SoAEntityHandle> birds, wasps, walkers;
        for (auto& b : c->m_orbs->m_orbPhysics.bodies())
        {
            auto f = b.parts != &c->m_orbs->m_orbParts ? c->m_orbs->m_orbFancyMovements[E.getOrb(b.owner).speciesIdx].flight
                                               : OrbFlight::None;
            if (f == OrbFlight::None) continue;
            auto& v = f == OrbFlight::Glide ? birds : wasps;
            if (v.size() < 8) v.push_back(b.owner);
        }
        {
            float sl = c->m_seaLevel;
            auto pos = t.pos;
            bool f = false;
            for (int k = 0; k < 3000 && !f; k++)
            {
                float a = k * .7f, r = k * 1.5f, x = pos.x + r * cos(a), z = pos.z + r * sin(a);
                auto hh = [&](float d)
                {
                    return c->heightAt(x + d, z);
                };
                if (hh(0) > sl + 3 && hh(0) < sl + 40 && hh(80) < sl - .5 && hh(300) < sl - .5 && hh(700) < sl - .5 &&
                    hh(1000) < sl - .5)
                {
                    t.pos = {x, c->heightAt(x, z), z};
                    f = true;
                }
            }
            printf("  shore %d\n", f);
            for (int k = 0; k < 60; k++)
            {
                t.velocity = {};
                g.run(1);
            }

            auto W = [&](float w)
            {
                c->m_windSpeed = w;
                auto p = cam.pos;
                c->m_waterSurface->m_started = false;
                for (int i = 0; i < 30; i++)
                    c->m_waterSurface->update(.1f, {c->m_windDirection.x, c->m_windDirection.y}, w, {p.x, p.z});
            };
            auto hill = t.pos;
            auto shore = [&](float d)
            {
                t.pos = {hill.x + d, 0, hill.z};
                t.pos.y = c->heightAt(t.pos.x, t.pos.z);
                t.velocity = {};
                for (int i = 0; i < 40; i++)
                {
                    t.velocity = {};
                    g.run(1);
                }
            };

            cover(.4);
            when(2026, 9, 15, 10);
            shore(63);
            auto& P = c->m_orbs->m_orbPhysics;
            float wind = argc > 2 ? atof(argv[2]) : 2;
            W(wind);
            look(dir(60, -8), 60);

            auto step = [&](float s, auto each)
            {
                for (int i = 0; i < s * 60; i++)
                {
                    c->m_waterSurface->update(1 / 60.f, {c->m_windDirection.x, c->m_windDirection.y}, wind,
                                              {cam.pos.x, cam.pos.z});
                    c->updateOrbPhysics(1 / 60.f);
                    each();
                }
            };
            auto quiet=[]{};
            auto body = [&](auto h) -> OrbBody&
            {
                return P.bodies()[E.getOrb(h).body];
            };
            // Fliers live further inland, so bring some along
            {
                int k = 0;
                for (auto* v : {&birds, &wasps})
                    for (auto h : *v)
                    {
                        glm::dvec3 q(t.pos.x + 10, 0, t.pos.z + (k++ - 8) * 3);
                        q.y = std::max<double>(c->heightAt(q.x, q.z), sl) + 3;
                        int i = E.getOrb(h).body;
                        if (i >= 0) P.bodies()[i].position = P.bodies()[i].previous = q;
                        else E.getTransform(h).pos = {(float)q.x, (float)q.y, (float)q.z};
                    }
                for (int i = 0; i < 6; i++)
                {
                    t.velocity = {};
                    g.run(1);
                }
                int in = 0;
                for (auto* v : {&birds, &wasps})
                    for (auto h : *v) in += E.getOrb(h).body >= 0;
                printf("  brought %zu birds, %zu wasps; %d in the physics\n", birds.size(), wasps.size(), in);
                ck("fliers came along", birds.size() == 8 && wasps.size() == 8 && in == 16);
                if (in < 16) return 1;
            }
            for (auto& b : P.bodies())
            {
                auto& o = E.getOrb(b.owner);
                bool fancy = b.parts != &c->m_orbs->m_orbParts;
                auto f = fancy ? c->m_orbs->m_orbFancyMovements[o.speciesIdx].flight : OrbFlight::None;
                auto& v = walkers;
                if (v.size() < 8 && f == OrbFlight::None && b.groundRadius < 1.2) v.push_back(b.owner);
            }
            auto put = [&](auto& v, float r, bool flying)
            {
                int k = 0;
                for (auto h : v)
                {
                    auto& b = body(h);
                    b.position =
                        b.previous = {t.pos.x + r + k % 2 * 4, sl + (flying ? .5 : 2), t.pos.z + (k - 3.5) * 5};
                    k++;
                    b.velocity = {};
                    b.spin = {};
                    b.asleep = false;
                    b.stillTime = 0;
                    b.holdsAttitude = false;
                    b.effort = {};
                    auto& o = E.getOrb(h).trip;
                    o = OrbTrip{};
                    if (flying)
                    {
                        b.velocity = {0, -9, 0};
                        o.mood = OrbMood::Flying;
                        o.goal = {t.pos.x - 20, t.pos.z};
                    }
                }
            };
            auto wet = [&](auto& v)
            {
                int n = 0;
                for (auto h : v) n += body(h).submerged > .05;
                return n;
            };
            printf("  %zu birds %zu wasps %zu walkers\n", birds.size(), wasps.size(), walkers.size());
            for (int fly = 0; fly < 2; fly++)
            {
                put(birds, 35, fly);
                put(wasps, 50, fly);
                std::set<uint32_t> dunked;
                step(1.5,
                     [&]
                     {
                         for (auto* v : {&birds, &wasps})
                             for (auto h : *v)
                                 if (body(h).submerged > .05) dunked.insert(h.index);
                     });
                for (auto h : birds)
                {
                    auto& b = body(h);
                    printf("   bird at %+.0f y %+.1f ground %+.1f sub %.2f mood %d\n", b.position.x - t.pos.x,
                           b.position.y - sl, c->heightAt(b.position.x, b.position.z) - sl, b.submerged,
                           (int)E.getOrb(h).trip.mood);
                }
                int bw = wet(birds), ww = wet(wasps);
                step(20, quiet);
                printf("  %s: birds wet %d -> %d, wasps wet %d -> %d\n", fly ? "knocked down in flight" : "dropped in",
                       bw, wet(birds), ww, wet(wasps));
                printf("  %zu of 16 went in\n", dunked.size());
                ck("fliers fell in", dunked.size() >= 12);
                ck("fliers get out of the water", wet(birds) + wet(wasps) <= 1);
            }
            for (auto* v : {&birds, &wasps})
                for (auto h : *v)
                {
                    auto& b = body(h);
                    auto& o = E.getOrb(h).trip;
                    if (b.submerged > .05)
                        printf("   wet flier r %.2f mood %d at %+.0f %+.0f sub %.2f sup %d holds %d rest %.1f wetTime "
                               "%.1f legTime %.1f v %.1f %.1f %.1f effort %.1f ground %.1f\n",
                               b.groundRadius, (int)o.mood, b.position.x - t.pos.x, b.position.z - t.pos.z, b.submerged,
                               b.supported, b.holdsAttitude, o.restTime, o.wetTime, o.legTime, b.velocity.x,
                               b.velocity.y, b.velocity.z, b.effort.y, c->heightAt(b.position.x, b.position.z));
                }
            // Called out of the sea
            put(walkers, 30, false);
            step(3, quiet);
            int before = wet(walkers);
            for (auto h : walkers)
            {
                auto& o = E.getOrb(h);
                OrbBehaviour::setGoal(o, {t.pos.x, t.pos.z}, 4 + body(h).radius);
                o.trip.called = true;
            }
            std::set<int> came;
            step(60,
                 [&]
                 {
                     for (size_t i = 0; i < walkers.size(); i++)
                     {
                         auto& b = body(walkers[i]);
                         if (std::hypot(b.position.x - t.pos.x, b.position.z - t.pos.z) < 9) came.insert(i);
                     }
                 });
            printf("  called: %d afloat, %zu of %zu came\n", before, came.size(), walkers.size());
            ck("orbs swim to whoever calls them", came.size() + 1 >= walkers.size());
            // Pushed off the shore: does it still go in?
            put(walkers, 8, false);
            for (auto h : walkers)
            {
                auto& b = body(h);
                b.position.y = b.previous.y = c->heightAt(b.position.x, b.position.z) + b.groundRadius;
                b.velocity = {7, 1, 0};
                b.shoved = b.startled = true;
            }
            std::set<int> swam;
            step(6,
                 [&]
                 {
                     for (size_t i = 0; i < walkers.size(); i++)
                         if (E.getOrb(walkers[i]).trip.mood == OrbMood::Swimming) swam.insert(i);
                 });
            printf("  shoved in: %zu of %zu swam\n", swam.size(), walkers.size());
            ck("shoved orbs end up in the sea", swam.size() >= walkers.size() / 2);
            // An orb at sea out of range bobs where physics would float it
            {
                auto h = walkers[0];
                auto& o = E.getOrb(h);
                auto& tr = E.getTransform(h);
                auto keep = tr.pos;
                tr.pos = {t.pos.x + 60, 0, t.pos.z};
                float bottom = 0, lo = 1e9, hi = -1e9;
                for (int i = 0; i < 600; i++)
                {
                    c->m_orbs->updateOrbBobbing(h, 1 / 60.f);
                    bottom = tr.pos.y - o.radius - sl;
                    lo = std::min(lo, bottom);
                    hi = std::max(hi, bottom);
                }
                printf("  far bob %.2f to %.2f radii\n", lo / o.radius, hi / o.radius);
                printf("  far away: its lowest point is %.2f radii under the sea\n", -bottom / o.radius);
                ck("far orbs float too", hi < -.5f * o.radius && lo > -1.1f * o.radius);
                tr.pos = keep;
            }
        }
        ck("no OpenGL errors", !glErrs);
    }
    return failures != 0;
}
