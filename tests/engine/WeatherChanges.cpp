/**
 * @file WeatherChanges.cpp
 * @brief The sea and the sky follow the weather.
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
            savePicture(std::move(p), {1920, 1080}, "WeatherChanges_" + tag + n);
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

            auto& ws = *c->m_waterSurface;
            auto& we = c->m_weather;
            // a slow change, as in the game: how fast does the pattern move at 200 m, against waves that keep their
            // direction?
            {
                float worst = 0;
                float hlo = 9, hhi = 0;
                glm::vec2 o(cam.pos.x, cam.pos.z);
                we.changesByItself = true;
                we.headFor(5, 120);
                c->m_windSpeed = 4;
                we.m_last = {{c->m_windDirection.x, c->m_windDirection.y}, 4, .4f};
                we.headFor(5, 120);
                {
                    float a = std::atan2(we.m_from.windDirection.y, we.m_from.windDirection.x) + 1.4f;
                    we.m_to.windDirection = {std::cos(a), std::sin(a)};
                }
                std::array<glm::dvec2, 14> last;
                for (int i = 0; i < 14; i++) last[i] = ws.m_waves[i].vector;
                auto a0 = std::atan2(ws.m_waves[8].vector.y, ws.m_waves[8].vector.x);
                float big = 0;
                for (int i = 0; i < 150 * 60; i++)
                {
                    c->updateWeather(1 / 60.f);
                    ws.update(1 / 60.f, {c->m_windDirection.x, c->m_windDirection.y}, c->m_windSpeed, o);
                    double e = 0;
                    for (int k = 0; k < 14; k++)
                    {
                        auto& w = ws.m_waves[k];
                        double moved = glm::length(w.vector - last[k]);
                        if (moved > 1e-9)
                        {
                            big = std::max(big, (float)w.height);
                            worst = std::max(worst, (float)(moved * 200 * w.height));
                        }
                        last[k] = w.vector;
                        e += w.height * w.height;
                    }
                    hlo = std::min<float>(hlo, std::sqrt(e));
                    hhi = std::max<float>(hhi, std::sqrt(e));
                }
                auto a1 = std::atan2(ws.m_waves[8].vector.y, ws.m_waves[8].vector.x);
                printf("  waves turned %.0f deg with the wind; highest that one was as it turned: %.4f m; sea %.2f to "
                       "%.2f; wind %.1f, clouds %.2f\n",
                       glm::degrees(std::remainder(a1 - a0, 6.2831853)), big, hlo, hhi, c->m_windSpeed,
                       c->m_cloudCover);
                ck("waves follow the wind", std::abs(glm::degrees(std::remainder(a1 - a0, 6.2831853)) - 80) < 12);
                ck("none sweeps sideways", big < .001f);
                ck("the wind has risen", c->m_windSpeed >= 8.5f);
            }
            // each kind from one place, by day
            {
                when(2026, 9, 15, 15);
                auto p = t.pos;
                const char* nm[] = {"a_calm", "b_fair", "c_fresh", "d_cloudy", "e_overcast", "f_gale"};
                for (int k = 0; k < 6; k++)
                {
                    we.headFor(k, .1f);
                    for (int i = 0; i < 20; i++) c->updateWeather(.05f);
                    ws.m_started = false;
                    for (int i = 0; i < 200; i++)
                        ws.update(.05f, {c->m_windDirection.x, c->m_windDirection.y}, c->m_windSpeed,
                                  {cam.pos.x, cam.pos.z});
                    t.pos = p;
                    look(dir(70, -3), 60);
                    save(px(), std::string("_") + nm[k]);
                    printf("  %-15s wind %.1f, clouds %.2f, frame %.2f ms\n", Weather::KINDS[k].name, c->m_windSpeed,
                           c->m_cloudCover, cost([&] { c->sRender(); }));
                }
            }
            // the scene itself keeps going
            {
                we.headFor(0, 2);
                wait(3);
                ck("the game changes it too", c->m_windSpeed <= 2.01f && !we.isTurning() && we.kind() == 0);
            }
        }
        ck("no OpenGL errors", !glErrs);
    }
    return failures != 0;
}
