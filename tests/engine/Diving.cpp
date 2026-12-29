/**
 * @file Diving.cpp
 * @brief Diving, swimming under water, and coming back up.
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
            savePicture(std::move(p), {1920, 1080}, "Diving_" + tag + n);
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
            auto sunAz = [&]
            {
                auto s = V(c->m_astroState.sunDirection);
                return glm::degrees(std::atan2(s.x, -s.z));
            };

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

            float seaYaw = glm::degrees(std::atan2(out.x, -out.y));
            auto rel = [&]
            {
                return cam.pos.y - c->seaAt(cam.pos.x, cam.pos.z).height;
            };
            float big = 0, lowest = 9;
            auto last = cam.pos;
            bool follow = false;
            auto go = [&](float s)
            {
                for (int i = 0; i < s * 60; i++)
                {
                    tick(1 / 60.f);
                    if (follow)
                    {
                        float j = glm::length(V(cam.pos) - V(last)) - glm::length(V(t.velocity)) / 60;
                        if (j > .1f)
                            printf("  jump %.3f: eyes %.2f->%.2f dive %.2f isD %d depth %.2f\n", j, last.y - sl,
                                   cam.pos.y - sl, c->m_onFoot->m_diveFactor, c->m_onFoot->m_isDiving, ph.waterDepth);
                        big = std::max(big, glm::length(V(cam.pos) - V(last)) - glm::length(V(t.velocity)) / 60);
                    }
                    follow = true;
                    last = cam.pos;
                    lowest = std::min(lowest, cam.pos.y - c->heightAt(cam.pos.x, cam.pos.z));
                }
            };
            auto put = [&](float away)
            {
                auto p = line + out * away;
                t.pos = {p.x, std::max(c->heightAt(p.x, p.y), sl - 1.3f), p.y};
                t.velocity = {};
                follow = false;
                c->m_onFoot->m_isDiving = false;
            };
            // 1. down, along, up
            put(60);
            aim(seaYaw, 0);
            follow = false;
            go(3);
            printf("  floating: eyes %.2f above\n", rel());
            big = 0;
            in2.crouch = true;
            go(1);
            printf("  1 s of C: eyes %.2f, diving %d\n", rel(), c->m_onFoot->m_isDiving);
            bool d1 = c->m_onFoot->m_isDiving && rel() < -.3;
            go(4);
            float bed = cam.pos.y - c->heightAt(cam.pos.x, cam.pos.z);
            printf("  5 s of C: eyes %.2f, %.2f above the bed\n", rel(), bed);
            ck("dives to the bed", d1 && bed > .3f && bed < .9f);
            in2.crouch = false;
            in2.forward = true;
            auto P1 = t.pos;
            go(3);
            float went = std::hypot(t.pos.x - P1.x, t.pos.z - P1.z);
            printf("  3 s forward: %.1f m, eyes %.2f\n", went, rel());
            ck("swims below the surface", went > 2.5 && rel() < -1);
            aim(seaYaw, 40);
            follow = false;
            P1 = t.pos;
            go(1);
            printf("  1 s looking up 40: rose %.2f\n", t.pos.y - P1.y);
            ck("goes where it looks", t.pos.y - P1.y > .3f);
            aim(seaYaw, -30);
            follow = false;
            go(3);
            in2.forward = false;
            P1 = t.pos;
            go(3);
            printf("  doing nothing 3 s: rose %.2f\n", t.pos.y - P1.y);
            ck("slowly rises", t.pos.y - P1.y > .3f && t.pos.y - P1.y < 1.5f);
            in2.jump = true;
            int k = 0;
            while (c->m_onFoot->m_isDiving && k++ < 600) go(1 / 60.f);
            in2.jump = false;
            printf("  Space: up after %.1f s\n", k / 60.);
            go(3);
            printf("  floating again: eyes %.2f above, depth %.2f, dive %.2f, near %.2f\n", rel(), ph.waterDepth,
                   c->m_onFoot->m_diveFactor, cd.nearPlane);
            ck("comes up and floats", !c->m_onFoot->m_isDiving && rel() >= .29f && rel() < .8f &&
                                          std::abs(ph.waterDepth - 1.3f) < .35f && c->m_onFoot->m_diveFactor == 0);
            // 2. towards the beach along the bed until they stand
            put(16);
            aim(seaYaw + 180, 0);
            follow = false;
            go(2);
            in2.crouch = true;
            go(2.5);
            in2.crouch = false;
            in2.forward = true;
            k = 0;
            while (ph.waterDepth > 0 && k++ < 3000) go(1 / 60.f);
            in2.forward = false;
            go(1);
            printf("  under water to the beach: dry after %.1f s, eyes %.2f above the ground, water %.2f, diving %d, "
                   "stretched %.2f\n",
                   k / 60., cam.pos.y - c->heightAt(cam.pos.x, cam.pos.z), ph.waterDepth, c->m_onFoot->m_isDiving,
                   c->m_onFoot->m_diveFactor);
            ck("stands up on the beach",
               ph.waterDepth < .4f && cam.pos.y - c->heightAt(cam.pos.x, cam.pos.z) > 1.6f && !c->m_onFoot->m_isDiving);
            printf("  biggest jump of the camera %.3f m, eyes at least %.2f m above the bed\n", big, lowest);
            ck("camera moves smoothly", big < .12);
            ck("never below the bed", lowest > .3f);
            // 3. slow frames
            put(60);
            aim(seaYaw, -60);
            follow = false;
            in2.crouch = in2.forward = true;
            for (int i = 0; i < 60; i++)
            {
                tick(.12f);
                lowest = std::min(lowest, cam.pos.y - c->heightAt(cam.pos.x, cam.pos.z));
            }
            still();
            in2.jump = true;
            for (int i = 0; i < 100; i++) tick(.12f);
            still();
            for (int i = 0; i < 30; i++) tick(.12f);
            printf("  slow frames: eyes %.2f above, lowest %.2f\n", rel(), lowest);
            ck("steady with slow frames", rel() >= .29f && lowest > .2f);
            // pictures
            auto shot = [&](float away, float under, float yaw, float pitch, double hour, const char* n)
            {
                when(2026, 9, 15, hour);
                auto p = line + out * away;
                aim(yaw, pitch);
                t.pos = {p.x, sl - under - .52f, p.y};
                c->m_onFoot->m_isDiving = true;
                c->m_onFoot->m_diveFactor = 1;
                t.velocity = {};
                auto dd = dir(yaw, pitch);
                cam.pos = {p.x, sl - under, p.y};
                cam.setOrientation(glm::quatLookAt(dd, glm::vec3(0, 1, 0)));
                c->m_lastFrameTime += 1.3f;
                cd.nearPlane = .2f;
                c->sRender();
                save(px(), std::string("_") + n);
            };
            float sunYaw = 0;
            {
                when(2026, 9, 15, 10);
                sunYaw = sunAz();
            }
            shot(25, 2, seaYaw + 180, -8, 10, "a_shore");
            shot(60, 1.6f, sunYaw, 12, 10, "b_sun");
            shot(60, 3.6f, sunYaw, 75, 12, "c_up");
            shot(30, 2, seaYaw + 90, -25, 12, "d_bed");
            shot(60, .6f, seaYaw, 4, 10, "e_near");
            shot(40, 2, seaYaw + 180, 5, 18.4, "f_dusk");
            shot(40, 2, seaYaw + 180, 5, 23, "g_night");
            shot(12, 1.2f, seaYaw + 180, -12, 23, "g_nightlamp");
            shot(40, -1, seaYaw + 180, 5, 18.4, "i_duskabove");
            shot(40, 2, seaYaw + 180, 30, 18, "j_dusk18");
            shot(8, .5f, seaYaw + 180, 5, 10, "h_shallow");
            {
                when(2026, 9, 15, 10);
                auto p = line + out * 30.f;
                cam.pos = {p.x, sl - 2, p.y};
                printf("  below %.3f ms", cost([&] { c->sRender(); }));
                cam.pos = {p.x, sl + 1, p.y};
                printf(", above %.3f ms\n", cost([&] { c->sRender(); }));
            }
        }
        ck("no OpenGL errors", !glErrs);
    }
    return failures != 0;
}
