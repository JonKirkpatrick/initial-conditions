/**
 * @file Splashes.cpp
 * @brief Splashes, rings and wakes.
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
        auto px = [&]
        {
            std::vector<unsigned char> p(1920 * 1080 * 4);
            glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glReadPixels(0, 0, 1920, 1080, GL_RGBA, GL_UNSIGNED_BYTE, p.data());
            return p;
        };
        auto save = [&](std::vector<unsigned char> p, std::string n)
        {
            savePicture(std::move(p), {1920, 1080}, "Splashes_" + tag + n);
        };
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
                    c->updateSplashes(1 / 60.f);
                    each();
                }
            };
            auto quiet=[]{};
            auto body = [&](auto h) -> OrbBody&
            {
                return P.bodies()[E.getOrb(h).body];
            };
            std::vector<SoAEntityHandle> birds, wasps, walkers;
            for (auto& b : P.bodies())
            {
                auto& o = E.getOrb(b.owner);
                bool fancy = b.parts != &c->m_orbs->m_orbParts;
                auto f = fancy ? c->m_orbs->m_orbFancyMovements[o.speciesIdx].flight : OrbFlight::None;
                auto& v = f == OrbFlight::Glide ? birds : f == OrbFlight::Hover ? wasps : walkers;
                if (v.size() < 8 && (f != OrbFlight::None || b.groundRadius < 1.2)) v.push_back(b.owner);
            }

            auto& Sp = *c->m_splashes;
            auto view = [&](const char* n)
            {
                g.run(1);
                save(px(), n);
            };
            look(dir(75, -16), 45);
            // everything else out of the way
            step(1, quiet);
            printf("  before: %d rings %d drops\n", Sp.ringCount(), Sp.dropCount());
            int k = 0;
            for (auto h : walkers)
            {
                auto& b = body(h);
                b.position = b.previous = {t.pos.x + 15 + k % 2 * 5, sl + 2.5 + k * .35, t.pos.z - 7 + k * 1.7};
                k++;
                b.velocity = {0, -3, 0};
                b.spin = {};
                b.asleep = false;
                b.stillTime = 0;
                b.holdsAttitude = false;
                b.effort = {};
                E.getOrb(h).trip = OrbTrip{};
            }
            int hits = 0, most = 0, mostR = 0;
            auto cnt = [&]
            {
                hits += P.splashes().size();
                most = std::max(most, Sp.dropCount());
                mostR = std::max(mostR, Sp.ringCount());
            };
            step(.45, cnt);
            view("_hit");
            cnt(); // Some may fall in during the frame for the picture
            step(.2, cnt);
            view("_hit2");
            cnt();
            step(.7, cnt);
            view("_after");
            printf("  splashes %d, most drops %d, most rings %d\n", hits, most, mostR);
            ck("each orb splashes", hits >= (int)walkers.size() && most > 50);
            step(1.6, cnt);
            view("_rings");
            step(10, cnt);
            view("_swim");
            printf("  swimming: %d rings %d drops\n", Sp.ringCount(), Sp.dropCount());
            ck("swimmers leave a wake", Sp.ringCount() > 10);
            {
                glBindTexture(GL_TEXTURE_2D, Sp.m_map);
                std::vector<float> m(1024 * 1024 * 4);
                glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_FLOAT, m.data());
                float s = 0;
                int bad = 0;
                for (float v : m)
                {
                    if (!std::isfinite(v)) bad++;
                    else s = std::max(s, std::abs(v));
                }
                printf("  map: steepest %.2f, bad %d\n", s, bad);
                ck("map is sane", !bad && s > .02 && s < 3);
            }
            {
                auto time = [&](auto f)
                {
                    GLuint q;
                    glGenQueries(1, &q);
                    double sum = 0;
                    for (int i = 0; i < 60; i++)
                    {
                        glBeginQuery(GL_TIME_ELAPSED, q);
                        f();
                        glEndQuery(GL_TIME_ELAPSED);
                        GLuint64 ns;
                        glGetQueryObjectui64v(q, GL_QUERY_RESULT, &ns);
                        if (i >= 30) sum += ns / 3e7;
                    }
                    return sum;
                };
                for (int i = 0; i < 60; i++) c->sRender();
                double m = time([&] { Sp.renderMap({cam.pos.x, cam.pos.z}); });
                sf::Clock ck2;
                for (int i = 0; i < 200; i++) c->updateSplashes(0);
                double cpu = ck2.getElapsedTime().asMicroseconds() / 2e5;
                printf("  %d rings: map %.3f ms GPU, update %.3f ms CPU\n", Sp.ringCount(), m, cpu);
                for (int i = 0; i < 900; i++)
                    Sp.stir({cam.pos.x + (i % 30) * 2 - 30, sl, cam.pos.z + (i / 30) * 2 - 30}, .8, 1);
                printf("  %d rings: map %.3f ms GPU\n", Sp.ringCount(),
                       time([&] { Sp.renderMap({cam.pos.x, cam.pos.z}); }));
            }
            when(2026, 9, 15, 18.3);
            view("_dusk");
        }
        ck("no OpenGL errors", !glErrs);
    }
    return failures != 0;
}
