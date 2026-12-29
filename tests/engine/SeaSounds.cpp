/**
 * @file SeaSounds.cpp
 * @brief The sound of the sea: how loud, from where, and when.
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
            float wind = argc > 2 ? atof(argv[2]) : 2;
            W(wind);
            look(dir(60, -8), 60);

            auto& ph = E.getPhysics(c->m_player);
            auto& in2 = E.getInput(c->m_player);
            auto still = [&]
            {
                in2.forward = in2.backward = in2.left = in2.right = in2.jump = in2.sprint = in2.crouch = in2.strafe =
                    false;
                in2.mouseDelta = {0, 0};
            };
            still();
            auto tick = [&](float dt)
            {
                c->m_waterSurface->update(dt, {c->m_windDirection.x, c->m_windDirection.y}, wind,
                                          {cam.pos.x, cam.pos.z});
                c->sMovement(dt);
                c->m_onFoot->sGaitAndFootsteps(dt);
                c->updateCamera(dt);
            };
            auto aim = [&](float yaw, float pitch)
            {
                auto d = dir(yaw, pitch);
                look(d, 60);
                t.setOrientation(glm::quatLookAt(glm::normalize(glm::vec3(d.x, d.y, d.z)), glm::vec3(0, 1, 0)));
            };

            cd.nearPlane = 1;
            auto& ws = *c->m_waterSurface;
            auto& sm = ws.m_shore;
            // the waterline east of the hill, and the way out to sea there
            float wx = 0;
            for (float d = 0; d < 300; d += .25f)
                if (c->heightAt(hill.x + d, hill.z) < sl)
                {
                    wx = hill.x + d;
                    break;
                }
            glm::vec2 line(wx, hill.z);
            auto s0 = sm.at(line);
            auto out = glm::normalize(s0.away);
            printf("  waterline: distance %.2f away %.2f %.2f exposure %.2f\n", s0.distance, s0.away.x, s0.away.y,
                   s0.exposure);

            auto step = [&](float dt)
            {
                ws.update(dt, {c->m_windDirection.x, c->m_windDirection.y}, wind, {cam.pos.x, cam.pos.z});
            };
            auto& ss = *c->m_seaSounds;
            auto dq = [&](const glm::vec2& p)
            {
                return sl - c->heightAt(p.x, p.y);
            };
            AudioManager::Instance().sfx.setMuted(false);
            sf::Listener::setGlobalVolume(0);
            ck("all sounds loaded",
               ss.m_wash.sound && ss.m_lapping.sound && Assets::Instance().findSoundBuffer("SeaBreaker3") &&
                   Assets::Instance().findSoundBuffer("SeaPlop2") && Assets::Instance().findSoundBuffer("SeaSplash2") &&
                   Assets::Instance().findSoundBuffer("SeaStroke2") && Assets::Instance().findSoundBuffer("SeaWade2"));
            auto listen = [&](float away, glm::vec2 face)
            {
                auto p = line + out * away;
                SeaSounds::Listener l;
                float h = std::max(c->heightAt(p.x, p.y), sl - 1.3f) + 1.72f;
                l.ears = {p.x, h, p.y};
                l.facing = face;
                l.aboveSea = h - sl;
                return l;
            };
            for (float w : {0.f, 3.f, 10.f})
            {
                W(w);
                std::string s;
                for (float a : {-140.f, -60.f, -30.f, -10.f, -2.f, 5.f, 20.f, 60.f, 140.f})
                {
                    auto l = listen(a, out);
                    for (int i = 0; i < 200; i++) ss.update(.05f, l, ws, dq, w);
                    char b[60];
                    snprintf(b, 60, " %.0fm %.2f/%.2f", a, ss.m_wash.gain, ss.m_lapping.gain);
                    s += b;
                }
                printf("  wind %.0f wash/lapping:%s\n", w, s.c_str());
            }
            // direction: on the beach, facing along the shore with the sea on the right, then on the left
            {
                glm::vec2 a(out.y, -out.x);
                auto l = listen(-15, a);
                l.facing = a;
                ss.update(.1f, l, ws, dq, 3);
                float r1 = glm::dot(out, glm::vec2(-a.y, a.x)), x1 = ss.m_wash.sound->getPosition().x;
                l.facing = -a;
                ss.update(.1f, l, ws, dq, 3);
                float x2 = ss.m_wash.sound->getPosition().x;
                printf("  sea to the right %.1f: heard at x %.2f, turned round %.2f\n", r1, x1, x2);
                ck("the sea is heard where it is", x1 * r1 > 0.1f && x2 * r1 < -0.1f);
                l.facing = out;
                ss.update(.1f, l, ws, dq, 3);
                ck("and in front", ss.m_wash.sound->getPosition().z < 0);
            }
            // breakers
            for (float w : {0.f, 3.f, 10.f})
            {
                W(w);
                wind = w;
                for (auto& v : ss.m_voices) v.sound->stop();
                for (auto& s : ss.m_spots) s = {};
                auto l = listen(-3, out);
                int n = 0;
                double lo = 9, hi = 0, sum = 0;
                float prev[3] = {};
                int most = 0;
                sf::Clock k;
                for (int i = 0; i < 60 * 60; i++)
                {
                    cam.pos = {(float)l.ears.x, (float)l.ears.y, (float)l.ears.z};
                    step(1 / 60.f);
                    ss.update(1 / 60.f, l, ws, dq, w);
                    most = std::max(most, (int)ss.m_voices.size());
                    for (int q = 0; q < 3; q++)
                    {
                        if (ss.m_spots[q].quiet == 3.f)
                        {
                            n++;
                            for (auto& v : ss.m_voices)
                                if (v.sound->getPlayingOffset().asSeconds() < .02f && !v.isPlayers)
                                {
                                    sum = ss.m_spots[q].breaksAt;
                                    lo = std::min<double>(lo, v.loudness);
                                    hi = std::max<double>(hi, v.loudness);
                                    auto b = ws.breakerAt({(float)v.place.x, (float)v.place.z},
                                                          dq({(float)v.place.x, (float)v.place.z}));
                                    if (ss.m_spots[q].quiet == 3.f)
                                    {
                                    }
                                }
                        }
                    }
                }
                printf("  wind %.0f: %d crests at three places in a minute (27.7 expected), loudness %.2f to %.2f, "
                       "breaking %.1f m out, %d voices, %.4f ms a frame\n",
                       w, n, lo, hi, sum, most, k.getElapsedTime().asSeconds() * 1000 / 3600);
                ck("a sound for each wave", n >= 24 && n <= 30 && most <= 14 && hi > .15 && lo < 1.2);
            }
            // splashes
            {
                auto l = listen(5, out);
                ss.update(.1f, l, ws, dq, 3);
                for (auto& v : ss.m_voices) v.sound->stop();
                auto on = [&]
                {
                    int n = 0;
                    for (auto& v : ss.m_voices) n += v.sound->getStatus() == sf::Sound::Status::Playing;
                    return n;
                };
                ss.splash(l.ears + glm::dvec3(5, 0, 0), .3f, 3);
                int a = on();
                ss.splash(l.ears + glm::dvec3(400, 0, 0), .3f, 3);
                int b = on();
                for (int i = 0; i < 60; i++) ss.splash(l.ears + glm::dvec3(5 + i * .1, 0, 0), 1, 6);
                int d = on();
                printf("  splashes: %d, far away %d, a crowd %d\n", a, b, d);
                ck("near ones heard, far ones not, crowds limited", a == 1 && b == 1 && d <= 14);
            }
            // menu
            {
                c->onExit();
                auto silent = [&]
                {
                    bool q = ss.m_wash.sound->getStatus() != sf::Sound::Status::Playing &&
                             ss.m_lapping.sound->getStatus() != sf::Sound::Status::Playing;
                    for (auto& v : ss.m_voices) q = q && v.sound->getStatus() != sf::Sound::Status::Playing;
                    return q;
                };
                ck("silent in the menu", silent());
                auto p = line - out * 3.f;
                t.pos = {p.x, c->heightAt(p.x, p.y), p.y};
                g.run(5);
                ck("back in the game", ss.m_wash.sound->getStatus() == sf::Sound::Status::Playing);
            }
            // really swimming and wading
            {
                for (auto& v : ss.m_voices) v.sound->stop();
                int strokes = 0, wades = 0;
                const void *st[2] = {Assets::Instance().findSoundBuffer("SeaStroke1"),
                                     Assets::Instance().findSoundBuffer("SeaStroke2")},
                           *wd[2] = {Assets::Instance().findSoundBuffer("SeaWade1"),
                                     Assets::Instance().findSoundBuffer("SeaWade2")};
                auto p = line + out * 0.5f;
                t.pos = {p.x, c->heightAt(p.x, p.y), p.y};
                aim(glm::degrees(std::atan2(out.x, -out.y)), 0);
                in2.forward = true;
                std::map<const void*, int> seen;
                for (int i = 0; i < 900; i++)
                {
                    tick(1 / 60.f);
                    ss.update(
                        1 / 60.f,
                        [&]
                        {
                            SeaSounds::Listener l;
                            l.ears = {cam.pos.x, cam.pos.y, cam.pos.z};
                            l.aboveSea = cam.pos.y - sl;
                            return l;
                        }(),
                        ws, dq, wind);
                    for (auto& v : ss.m_voices)
                        if (v.isPlayers && v.sound->getStatus() == sf::Sound::Status::Playing && v.carries == 1.f)
                        {
                            const void* b = &v.sound->getBuffer();
                            if (b == st[0] || b == st[1]) strokes++;
                            if (b == wd[0] || b == wd[1]) wades++;
                            v.sound->stop();
                        }
                }
                {
                    auto side = glm::vec2(-out.y, out.x);
                    auto p = line + out * 2.5f;
                    t.pos = {p.x, c->heightAt(p.x, p.y), p.y};
                    aim(glm::degrees(std::atan2(side.x, -side.y)), 0);
                    for (int i = 0; i < 360; i++)
                    {
                        tick(1 / 60.f);
                        for (auto& v : ss.m_voices)
                            if (v.isPlayers && v.sound->getStatus() == sf::Sound::Status::Playing)
                            {
                                const void* b = &v.sound->getBuffer();
                                if (b == wd[0] || b == wd[1])
                                {
                                    wades++;
                                    v.sound->stop();
                                }
                            }
                    }
                }
                still();
                printf("  15 s into the sea: %d steps in water, %d strokes, depth %.1f swimming %d\n", wades, strokes,
                       ph.waterDepth, ph.isSwimming);
                ck("wading and swimming are heard", wades > 3 && strokes > 4);
            }
        }
        ck("no OpenGL errors", !glErrs);
    }
    return failures != 0;
}
