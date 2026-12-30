/**
 * @file Swimming.cpp
 * @brief Walking into the sea, swimming, and coming out again.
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
            savePicture(std::move(p), {1920, 1080}, "Swimming_" + tag + n);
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
            sf::Vector3f pos{11874, 0, 8309}; // By the harbour, which has a gentle beach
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
            auto hs = [&]
            {
                return std::hypot(t.velocity.x, t.velocity.z);
            };
            auto above = [&]
            {
                return cam.pos.y - c->seaAt(cam.pos.x, cam.pos.z).height;
            };
            auto aim = [&](float yaw, float pitch)
            {
                auto d = dir(yaw, pitch);
                look(d, 60);
                t.setOrientation(glm::quatLookAt(glm::normalize(glm::vec3(d.x, d.y, d.z)), glm::vec3(0, 1, 0)));
            };
            auto view = [&](const char* n)
            {
                auto k = t.pos;
                auto v = t.velocity;
                g.run(1);
                t.pos = k;
                t.velocity = v;
                save(px(), n);
            };
            auto home = t.pos;
            // land first
            t.pos.x -= 25;
            t.pos.y = c->heightAt(t.pos.x, t.pos.z);
            aim(270, 0);
            in2.forward = true;
            for (int i = 0; i < 30; i++) tick(1 / 60.f);
            float land = hs();
            still();
            printf("  on land %.2f m/s, depth %.2f, near %.2f\n", land, ph.waterDepth,
                   E.getCamera(c->m_camera).nearPlane);
            ck("no water on land", ph.waterDepth == 0 && !ph.isSwimming);
            {
                double sum = 0;
                for (int k = 0; k < 8; k++)
                {
                    t.pos = {home.x - 150 - k * 20, 0, home.z};
                    t.pos.y = c->heightAt(t.pos.x, t.pos.z);
                    t.velocity = {};
                    aim(k * 45, 0);
                    in2.forward = true;
                    in2.sprint = k % 2;
                    auto p = t.pos;
                    for (int i = 0; i < 60; i++)
                    {
                        c->sMovement(1 / 60.f);
                        c->updateCamera(1 / 60.f);
                    }
                    sum += std::hypot(t.pos.x - p.x, t.pos.z - p.z);
                    still();
                }
                printf("  LAND %.4f m in 8 walks\n", sum);
            }
            // 1. Walk into the sea
            t.pos = home;
            t.velocity = {};
            aim(90, -5);
            in2.forward = true;
            float low = 9, deepest = 0, began = -1;
            double jump = 0;
            auto last = cam.pos;
            std::map<int, std::pair<double, int>> sp;
            int flips = 0;
            bool was = false;
            bool shot = false;
            int skip = 0;
            for (int i = 0; i < 60 * 22; i++)
            {
                tick(1 / 60.f);
                if (i > 30 && i > skip)
                {
                    jump = std::max(jump, (double)std::abs(cam.pos.y - last.y));
                }
                last = cam.pos;
                if (ph.waterDepth > 0)
                {
                    low = std::min(low, above());
                    deepest = std::max(deepest, ph.waterDepth);
                    int k = ph.isSwimming ? 100 : int(ph.waterDepth * 4);
                    sp[k].first += hs();
                    sp[k].second++;
                }
                if (ph.isSwimming != was)
                {
                    flips++;
                    was = ph.isSwimming;
                    if (was && began < 0) began = i / 60.f;
                }
                if (!shot && ph.waterDepth > .35)
                {
                    shot = true;
                    aim(90, -35);
                    view("_wade");
                    aim(90, -5);
                    skip = i + 30; // On a busy computer that frame is long, and they fall a little after it
                }
            }
            for (auto& [k, v] : sp)
                if (k == 100) printf("  swimming: %.2f m/s\n", v.first / v.second);
                else printf("  %.2f m deep: %.2f m/s\n", k / 4., v.first / v.second);
            printf("  swims after %.1f s, %d changes, eyes at least %.2f above the sea, deepest %.2f, biggest camera "
                   "step %.3f m\n",
                   began, flips, low, deepest, jump);
            ck("walks in and swims", ph.isSwimming && began > 0);
            ck("eyes stay above water", low > .28);
            ck("camera moves smoothly", jump < .12);
            // 2. Float
            still();
            for (int i = 0; i < 180; i++) tick(1 / 60.f);
            double m = 0, v2 = 0, lo = 9, hi = -9, sy = 0;
            auto p0 = t.pos;
            double y0 = 1e9, y1 = -1e9;
            for (int i = 0; i < 900; i++)
            {
                tick(1 / 60.f);
                double a = above();
                m += a;
                v2 += a * a;
                lo = std::min(lo, a);
                hi = std::max(hi, a);
                y0 = std::min(y0, (double)cam.pos.y);
                y1 = std::max(y1, (double)cam.pos.y);
            }
            m /= 900;
            printf("  floating: eyes %.2f m above the water (%.2f to %.2f), riding %.2f m up and down, drifting %.2f "
                   "m/s, near %.2f\n",
                   m, lo, hi, y1 - y0, std::hypot(t.pos.x - p0.x, t.pos.z - p0.z) / 15,
                   E.getCamera(c->m_camera).nearPlane);
            ck("floats with eyes just above water", m > .35 && m < .5 && lo > .29);
            aim(90, -3);
            view("_float");
            aim(270, -3);
            view("_shore");
            aim(90, -60);
            view("_down");
            // 3. Speeds and kick
            aim(90, 0);
            in2.forward = true;
            in2.sprint = true;
            for (int i = 0; i < 180; i++) tick(1 / 60.f);
            printf("  sprinting swimmer %.2f m/s, %d rings\n", hs(), c->m_splashes->ringCount());
            view("_fast");
            still();
            for (int i = 0; i < 180; i++) tick(1 / 60.f);
            {
                double top = -9;
                in2.jump = true;
                tick(1 / 60.f);
                in2.jump = false;
                for (int i = 0; i < 60; i++)
                {
                    tick(1 / 60.f);
                    top = std::max(top, (double)above());
                }
                printf("  a kick lifts the eyes to %.2f m\n", top);
                ck("jump kicks up", top > m + .15 && top < 2);
            }
            // 4. Dive from high
            t.pos.y += 7;
            t.velocity = {};
            ph.isSwimming = false;
            ph.waterDepth = 0;
            int drops = 0;
            low = 9;
            for (int i = 0; i < 300; i++)
            {
                tick(1 / 60.f);
                drops = std::max(drops, c->m_splashes->dropCount());
                low = std::min(low, above());
            }
            printf("  fell in: %d drops, eyes at least %.2f above, then depth %.2f\n", drops, low, ph.waterDepth);
            ck("falling in splashes and floats", drops > 50 && ph.isSwimming && low > .28);
            // 5. Slow frames
            {
                bool bad = false;
                for (float dt : {.05f, .1f, .25f, .5f})
                    for (int i = 0; i < 200; i++)
                    {
                        in2.forward = i % 40 < 20;
                        in2.right = i % 30 < 9;
                        tick(dt);
                        if (!std::isfinite(t.pos.y) || above() > 4 || above() < .28) bad = true;
                    }
                printf("  slow frames: eyes %.2f above\n", above());
                ck("steady with slow frames", !bad);
                still();
            }
            // 6. Back to the beach
            t.pos = {home.x + 45, sl - 1.3f, home.z};
            t.velocity = {};
            for (int i = 0; i < 60; i++) tick(1 / 60.f);
            aim(270, 0);
            in2.forward = true;
            int out = -1;
            jump = 0;
            last = cam.pos;
            for (int i = 0; i < 60 * 40 && out < 0; i++)
            {
                tick(1 / 60.f);
                if (i > 2) jump = std::max(jump, (double)std::abs(cam.pos.y - last.y));
                last = cam.pos;
                if (ph.waterDepth == 0 && c->heightAt(t.pos.x, t.pos.z) > sl + .8) out = i;
            }
            printf("  back on land after %.1f s, biggest camera step %.3f, near %.2f\n", out / 60., jump,
                   E.getCamera(c->m_camera).nearPlane);
            ck("swims back ashore", out > 0 && ph.onGround);
            ck("and climbs out smoothly", jump < .2);
            // 7. Sprint through the shallows
            still();
            t.pos = home;
            t.velocity = {};
            aim(90, -20);
            in2.forward = in2.sprint = true;
            bool done = false;
            for (int i = 0; i < 600 && !done; i++)
            {
                tick(1 / 60.f);
                if (ph.waterDepth > .25 && c->m_splashes->dropCount() > 40)
                {
                    done = true;
                    view("_run");
                }
            }
            still();
            ck("feet splash", done);
        }
        ck("no OpenGL errors", !glErrs);
    }
    return failures != 0;
}
