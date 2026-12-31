/**
 * @file ShoreWaves.cpp
 * @brief Waves along the shore, drawn and floated on.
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
            savePicture(std::move(p), {1920, 1080}, "ShoreWaves_" + tag + n);
        };
        auto V = [](auto v)
        {
            return glm::vec3(v.x, v.y, v.z);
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
        auto cost = [&](auto f)
        {
            std::vector<double> v;
            for (int i = 0; i < 100; i++) f();
            for (int i = 0; i < 60; i++)
            {
                glFinish();
                glBeginQuery(GL_TIME_ELAPSED, q);
                f();
                glEndQuery(GL_TIME_ELAPSED);
                GLuint64 n;
                glGetQueryObjectui64v(q, GL_QUERY_RESULT, &n);
                v.push_back(n / 1e6);
            }
            std::sort(v.begin(), v.end());
            return v[10];
        };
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

            auto& in2 = E.getInput(c->m_player);
            auto still = [&]
            {
                in2.forward = in2.backward = in2.left = in2.right = in2.jump = in2.sprint = in2.crouch = in2.strafe =
                    false;
                in2.mouseDelta = {0, 0};
            };
            still();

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
            {
                float worst = 0;
                int n = 0;
                for (int i = -250; i < 250; i++)
                    for (int j = -250; j < 250; j += 10)
                    {
                        glm::vec2 p = line + glm::vec2(i * 2.f, j * 2.f);
                        float h = c->heightAt(p.x, p.y) - sl, h2 = c->heightAt(p.x + 2, p.y) - sl;
                        if ((h > 0) != (h2 > 0))
                        {
                            worst = std::max(worst, std::abs(sm.at(p).distance));
                            n++;
                        }
                    }
                printf("  waterlines %d, furthest the map puts one %.1f m\n", n, worst);
            }
            auto place = [&](glm::vec3 p, float yaw, float pitch)
            {
                auto d = dir(yaw, pitch);
                t.pos = {p.x, c->heightAt(p.x, p.z), p.z};
                t.velocity = {};
                look(d, 60);
                cam.pos = {p.x, p.y, p.z};
                cam.setOrientation(glm::quatLookAt(d, glm::vec3(0, 1, 0)));
            };
            float seaYaw = glm::degrees(std::atan2(out.x, -out.y));
            auto step = [&](float dt)
            {
                ws.update(dt, {c->m_windDirection.x, c->m_windDirection.y}, wind, {cam.pos.x, cam.pos.z});
            };
            // 1. drawn sea against the one that characters float on
            {
                glEnable(GL_DEPTH_TEST);
                double worst = 0, sum = 0;
                long n = 0;
                double hi = -9, lo = 9;
                for (float away : {6.f, 15.f, 30.f, 60.f, 100.f})
                {
                    auto p = line + out * away;
                    place({p.x, sl + 22, p.y}, seaYaw, -89);
                    for (int k = 0; k < 4; k++)
                    {
                        step(1.7f);
                        c->sRender();
                        std::vector<float> d(1920 * 1080);
                        glBindFramebuffer(GL_FRAMEBUFFER, 0);
                        glReadPixels(0, 0, 1920, 1080, GL_DEPTH_COMPONENT, GL_FLOAT, d.data());
                        auto view = glm::make_mat4(Camera::getViewMatrix(cam).data()),
                             proj = glm::make_mat4(Camera::getProjectionMatrix(cd).data());
                        auto rot = glm::mat3(view);
                        double w = 0;
                        for (int y = 300; y < 800; y += 37)
                            for (int x = 500; x < 1400; x += 41)
                            {
                                float z = d[y * 1920 + x];
                                if (z >= 1) continue;
                                float ndc = z * 2 - 1, l = cd.nearPlane * cd.farPlane /
                                                           (cd.farPlane - ndc * (cd.farPlane - cd.nearPlane));
                                glm::vec3 v(((x + .5f) / 960 - 1) / proj[0][0] * l,
                                            ((y + .5f) / 540 - 1) / proj[1][1] * l, -l);
                                auto q = V(cam.pos) + glm::transpose(rot) * v;
                                float land = c->heightAt(q.x, q.z),
                                      s = sl + ws.surfaceAt({q.x, q.z}, sl - land, sl).height;
                                if (s < land + .1f) continue;
                                double e = std::abs(q.y - s);
                                w = std::max(w, e);
                                sum += e;
                                n++;
                                hi = std::max(hi, (double)s - sl);
                                lo = std::min(lo, (double)s - sl);
                            }
                        worst = std::max(worst, w);
                        if (k == 3) printf("  %3.0f m out: worst difference %.3f m\n", away, w);
                    }
                }
                printf("  drawn against floated on: mean %.4f worst %.3f over %ld points, sea from %.2f to %.2f\n",
                       sum / n, worst, n, lo, hi);
                ck("drawn sea is the one things float on", n > 1000 && sum / n < .02 && worst < .12);
                ck("never above the highest wave", hi <= ws.highestWave());
            }
            // 2. waves run ashore, and rise says how height changes
            {
                float bad = 0;
                for (float away : {8.f, 20.f, 40.f})
                {
                    auto p = line + out * away;
                    float dep = sl - c->heightAt(p.x, p.y);
                    for (int k = 0; k < 200; k++)
                    {
                        auto a = ws.shoreWave(sm.at(p), p, dep);
                        step(.01f);
                        auto b = ws.shoreWave(sm.at(p), p, dep);
                        bad = std::max(bad, std::abs((b.height - a.height) / .01f - (a.rising + b.rising) * .5f));
                    }
                }
                printf("  rise against change of height: worst %.3f m/s\n", bad);
                ck("rising matches", bad < .05);
                auto crest = [&]
                {
                    float best = -9, at = 0;
                    for (float a = 12; a < 34; a += .1f)
                    {
                        auto p = line + out * a;
                        float h = ws.shoreWave(sm.at(p), p, sl - c->heightAt(p.x, p.y)).height;
                        if (h > best)
                        {
                            best = h;
                            at = a;
                        }
                    }
                    return at;
                };
                int in = 0, total = 0;
                for (int k = 0; k < 200; k++)
                {
                    float a = crest();
                    step(.1f);
                    float b = crest();
                    if (std::abs(a - b) < 2 && a > 12.3f && a < 33.5f && b > 12.05f)
                    {
                        total++;
                        in += b < a;
                    }
                }
                printf("  crest moves ashore in %d of %d\n", in, total);
                ck("waves run ashore", total > 30 && in > total * .9);
            }
            // 3. a new map agrees with the old one
            {
                auto old = std::vector<ShoreMap::Shore>();
                std::vector<glm::vec2> ps;
                for (int i = -40; i < 40; i++)
                    for (int j = -40; j < 40; j++) ps.push_back(line + glm::vec2(i * 6, j * 6));
                for (auto p : ps) old.push_back(sm.at(p));
                auto h = [&](float x, float z)
                {
                    return c->heightAt(x, z);
                };
                sf::Clock k;
                for (int i = 0; i < 200 && sm.m_next.valid(); i++)
                {
                    sf::sleep(sf::milliseconds(10));
                    sm.follow(sm.m_askedCentre, h, sl, glm::vec2(-.94, .34), sm.m_askedVersion);
                }
                std::vector<double> ms;
                for (int r = 0; r < 6; r++)
                {
                    sf::Clock q;
                    sm.follow(sm.m_askedCentre + glm::vec2(140, 0) * (r % 2 ? -1.f : 1.f), h, sl, glm::vec2(-.94, .34),
                              sm.m_askedVersion);
                    ms.push_back(q.getElapsedTime().asMicroseconds() / 1e3);
                    sf::Clock w;
                    while (sm.m_next.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                        sf::sleep(sf::milliseconds(1));
                    if (!r) printf("  measured in the background in %.0f ms\n", w.getElapsedTime().asSeconds() * 1e3);
                }
                sf::Clock q;
                sm.show(sm.m_next.get());
                printf("  asking costs %.2f to %.2f ms, showing %.2f ms\n", *std::min_element(ms.begin(), ms.end()),
                       *std::max_element(ms.begin(), ms.end()), q.getElapsedTime().asMicroseconds() / 1e3);
                float wd = 0, we = 0;
                for (size_t i = 0; i < ps.size(); i++)
                {
                    auto n = sm.at(ps[i]);
                    if (std::abs(old[i].distance) < 140)
                    {
                        wd = std::max(wd, std::abs(n.distance - old[i].distance));
                        we = std::max(we, std::abs(n.exposure - old[i].exposure));
                    }
                }
                printf("  after moving on: distance changes by %.3f m, exposure %.3f\n", wd, we);
                ck("maps agree", wd < .05 && we < .02);
            }
            // 4. cost
            {
                auto p = line - out * 8.f;
                place({p.x, c->heightAt(p.x, p.y) + 1.7f, p.y}, seaYaw, -6);
                printf("  frame %.2f ms on the graphics card\n", cost([&] { c->sRender(); }));
            }
            // 5. pictures
            {
                when(2026, 9, 15, 10);
                auto p = line - out * 8.f;
                for (int k = 0; k < 6; k++)
                {
                    place({p.x, c->heightAt(p.x, p.y) + 1.7f, p.y}, seaYaw + 35, -7);
                    for (int i = 0; i < 11; i++) step(.1f);
                    c->sRender();
                    save(px(), "_t" + std::to_string(k));
                }
                p = line - out * 12.f;
                for (int k = 0; k < 2; k++)
                {
                    place({p.x, sl + 22, p.y}, seaYaw + 50, -24);
                    for (int i = 0; i < 16; i++) step(.1f);
                    c->sRender();
                    save(px(), "_above" + std::to_string(k));
                }
            }
        }
        ck("no OpenGL errors", !glErrs);
    }
    return failures != 0;
}
