/**
 * @file OrbsFloating.cpp
 * @brief Orbs dropped offshore float, and swim ashore.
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
            savePicture(std::move(p), {1920, 1080}, "OrbsFloating_" + tag + n);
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
            auto& P = c->m_orbs->m_orbPhysics;
            float wind = argc > 2 ? atof(argv[2]) : 2;
            W(wind);
            look(dir(60, -8), 60);
            auto surf = [&](float x, float z)
            {
                return sl + c->m_waterSurface->surfaceAt({x, z}, sl - c->heightAt(x, z), sl).height;
            };
            // 1. Physics water against the drawn water, from the depth buffer
            {
                c->sRender();
                std::vector<float> d(1920 * 1080);
                glReadPixels(0, 0, 1920, 1080, GL_DEPTH_COMPONENT, GL_FLOAT, d.data());
                auto vp = glm::dmat4(glm::make_mat4(Camera::getProjectionMatrix(E.getCamera(c->m_camera)).data())) *
                          glm::dmat4(glm::make_mat4(Camera::getViewMatrix(E.getTransform(c->m_camera)).data()));
                auto inv = glm::inverse(vp);
                double sum = 0, worst = 0, flat = 0;
                int n = 0;
                for (int y = 250; y < 660; y += 10)
                    for (int x = 20; x < 1900; x += 40)
                    {
                        float z = d[y * 1920 + x];
                        if (z >= 1) continue;
                        glm::dvec4 p = inv * glm::dvec4((x + .5) / 960 - 1, (y + .5) / 540 - 1, z * 2 - 1., 1);
                        p /= p.w;
                        double away = std::hypot(p.x - cam.pos.x, p.z - cam.pos.z);
                        if (away > 60 || c->heightAt(p.x, p.z) > sl - 1) continue;
                        double e = std::abs(p.y - surf(p.x, p.z));
                        sum += e;
                        flat += std::abs(p.y - sl);
                        worst = std::max(worst, e);
                        n++;
                    }
                printf("  wind %.0f: drawn sea against physics: %d places, off by %.3f m, worst %.3f; waves themselves "
                       "%.3f m\n",
                       wind, n, sum / n, worst, flat / n);
                ck("physics water matches the drawn water", n > 200 && sum / n < .04);
            }
            // 2. Orbs dropped offshore
            std::vector<std::pair<double, int>> near;
            for (int i = 0; i < (int)P.bodies().size(); i++)
            {
                auto& b = P.bodies()[i];
                near.push_back({glm::distance(b.position, glm::dvec3(t.pos.x, t.pos.y, t.pos.z)), i});
            }
            std::sort(near.begin(), near.end());
            std::vector<SoAEntityHandle> ours;
            for (int k = 0; k < 60 && k < (int)near.size(); k++)
            {
                auto& b = P.bodies()[near[k].second];
                float a = (k % 10 - 4.5f) * 5, r = 32 + (k / 10) * 7;
                b.position = b.previous = {t.pos.x + r, sl + 3, t.pos.z + a};
                b.velocity = {};
                b.spin = {float(k % 5 - 2), 0, float(k % 3 - 1)};
                b.asleep = false;
                b.stillTime = 0;
                b.holdsAttitude = false;
                b.effort = {};
                auto& o = E.getOrb(b.owner);
                o.trip = OrbTrip{};
                ours.push_back(b.owner);
            }
            auto step = [&](float s, auto each)
            {
                for (int i = 0; i < s * 60; i++)
                {
                    c->m_waterSurface->update(1 / 60.f, {c->m_windDirection.x, c->m_windDirection.y}, wind,
                                              {cam.pos.x, cam.pos.z});
                    c->updateOrbPhysics(1 / 60.f);
                    each(i);
                }
            };
            auto body = [&](auto h) -> OrbBody&
            {
                return P.bodies()[E.getOrb(h).body];
            };
            auto count = [&](const char* n)
            {
                std::map<int, int> m;
                int wet = 0, dry = 0, nan = 0;
                double under = 0;
                for (auto h : ours)
                {
                    auto& b = body(h);
                    if (!std::isfinite(b.position.y))
                    {
                        nan++;
                        continue;
                    }
                    m[(int)E.getOrb(h).trip.mood]++;
                    float g = c->heightAt(b.position.x, b.position.z);
                    (b.submerged > .05 ? wet : dry)++;
                    under = std::min(under, b.position.y - b.groundRadius - g);
                }
                printf("  %-9s wet %d dry %d nan %d deepest %.2f | rest %d bounce %d roll %d fly %d land %d swim %d\n",
                       n, wet, dry, nan, under, m[0], m[1], m[2], m[3], m[4], m[5]);
                return std::array<int, 3>{wet, dry, nan};
            };
            std::set<int> was, ever;
            std::map<int, std::string> last;
            int back = 0;
            auto quiet = [&](int)
            {
                for (int i = 0; i < (int)ours.size(); i++)
                {
                    auto& b = body(ours[i]);
                    float g = c->heightAt(b.position.x, b.position.z);
                    if (g > sl + .8)
                    {
                        was.insert(i);
                        ever.insert(i);
                        auto& o = E.getOrb(ours[i]);
                        char q[200];
                        snprintf(q, 200,
                                 "mood %d ashore %d holds %d tucked %d sup %d startled %d v %.1f %.1f %.1f goal %+.1f "
                                 "m rest %.1f loose %.1f up %.2f r %.2f",
                                 (int)o.trip.mood, o.trip.ashore, b.holdsAttitude, b.tucked, b.supported, b.startled,
                                 b.velocity.x, b.velocity.y, b.velocity.z,
                                 c->heightAt(o.trip.goal.x, o.trip.goal.y) - sl, o.trip.restTime, o.trip.looseTime,
                                 (b.orientation * glm::vec3(0, 1, 0)).y, b.groundRadius);
                        last[i] = q;
                    }
                    else if (g < sl - .3 && was.erase(i))
                    {
                        back++;
                        if (back % 5 == 1) printf("  back: %s\n", last[i].c_str());
                    }
                }
            };
            step(3, quiet);
            count("3 s");
            double sub = 0, up = 0, off = 0, worstUp = 1;
            int n = 0;
            std::vector<glm::dvec3> st;
            for (auto h : ours) st.push_back(body(h).position);
            step(2,
                 [&](int)
                 {
                     for (auto h : ours)
                     {
                         auto& b = body(h);
                         auto& o = E.getOrb(h);
                         if (o.trip.mood != OrbMood::Swimming || o.trip.restTime < 0) continue;
                         sub += b.submerged;
                         double u = (b.orientation * glm::vec3(0, 1, 0)).y;
                         up += u;
                         worstUp = std::min(worstUp, u);
                         n++;
                     }
                 });
            double dx = 0;
            for (size_t k = 0; k < ours.size(); k++) dx += body(ours[k]).position.x - st[k].x;
            printf("  drifting: under water %.2f (density .35), upright %.3f, worst %.2f, drift %.2f m/s east\n",
                   sub / n, up / n, worstUp, dx / ours.size() / 2);
            ck("they float at the right depth", std::abs(sub / n - .35) < .06);
            ck("and upright", up / n > .93);
            g.run(1);
            look(dir(75, -10), 50);
            save(px(), "_drift");
            step(8, quiet);
            count("13 s");
            look(dir(75, -10), 50);
            save(px(), "_swim");
            {
                sf::Clock k;
                step(5, quiet);
                printf("  orb physics %.2f ms a frame, %zu bodies, %d awake\n",
                       k.getElapsedTime().asMicroseconds() / 300000., P.bodies().size(), P.awakeCount());
            }
            {
                int wet = 0;
                for (auto& b : P.bodies()) wet += !b.asleep && b.submerged > 0;
                sf::Clock k;
                float q = 0;
                for (int i = 0; i < 100000; i++) q += surf(t.pos.x + 40 + i * .0003f, t.pos.z);
                double ns = k.getElapsedTime().asMicroseconds() / 100.;
                printf("  one water query %.0f ns, %d awake in the water: %.3f ms a frame (%g)\n", ns, wet,
                       ns * wet * 2e-6, q * 0);
            }
            {
                auto nn = [&](float x, float z)
                {
                    return c->normalAt(x, z);
                };
                for (int e = 8; e < 100; e += 8)
                    printf("  inland %d m: height %.1f normal %.3f\n", e, c->heightAt(t.pos.x + 8 - e, t.pos.z) - sl,
                           nn(t.pos.x + 8 - e, t.pos.z).y);
            }
            for (int s = 0; s < 6; s++)
            {
                step(20, quiet);
                auto r = count((std::to_string(38 + 20 * s) + " s").c_str());
                if (s == 5)
                {
                    printf("  %d times one went back in\n", back);
                    printf("  %zu of 60 got ashore\n", ever.size());
                    ck("nearly all got ashore within two and a half minutes", ever.size() >= 58);
                    ck("nothing broke", r[2] == 0);
                }
            }
            for (auto h : ours)
            {
                auto& b = body(h);
                auto& o = E.getOrb(h);
                if (b.submerged > .05)
                    printf("   left: r %.2f %s mood %d at %+.0f %+.0f ground %.1f sub %.2f supported %d shore %d rest "
                           "%.1f goal %.0f %.0f\n",
                           b.groundRadius, b.parts == &c->m_orbs->m_orbParts ? "creature" : "fancy", (int)o.trip.mood,
                           b.position.x - t.pos.x, b.position.z - t.pos.z, c->heightAt(b.position.x, b.position.z),
                           b.submerged, b.supported, o.trip.knowsShore, o.trip.restTime, o.trip.goal.x - t.pos.x,
                           o.trip.goal.y - t.pos.z);
            }
            look(dir(75, -10), 50);
            save(px(), "_end");
        }
        ck("no OpenGL errors", !glErrs);
    }
    return failures != 0;
}
