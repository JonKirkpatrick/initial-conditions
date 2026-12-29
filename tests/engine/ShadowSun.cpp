/**
 * @file ShadowSun.cpp
 * @brief Shadows move with the sun once a minute, and hold still in between.
 */

#include "Harness.h"

static glm::vec2 directionOf(float y)
{
    return {std::cos(glm::radians(y)), -std::sin(glm::radians(y))};
}

const sf::Vector2u testWindow{960, 540};

int main()
{
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& t = E.getTransform(c->m_player);
        auto wait = [&](float s)
        {
            g.wait(s);
        };

        wait(1);

        wait(1);
        t.pos.y = c->heightAt(t.pos.x, t.pos.z);
        t.setRotation(0, 0, 0);
        ck("settings per species", c->m_orbs->m_orbMovements.size() == 7 && c->m_orbs->m_orbFancyMovements.size() == 5 &&
                                       c->m_orbs->m_orbMovements[4].strength == 6.5f && c->m_orbs->m_orbFancyMovements[1].angle == 60);

        auto look = [&](double px, double pz, double tx, double tz, float up, float ty, const char* n)
        {
            for (int k = 0; k < 4; k++)
            {
                t.velocity = {};
                E.getPhysics(c->m_player).onGround = false;
                t.pos = {float(px), c->heightAt(px, pz) + up, float(pz)};
                float dx = tx - px, dz = tz - pz, dy = c->heightAt(tx, tz) + ty - (t.pos.y + 1.72f);
                t.setRotation(glm::degrees(std::atan2(dy, std::hypot(dx, dz))), glm::degrees(std::atan2(-dx, -dz)), 0);
                if (k < 3) g.run(1);
                else g.snap(n);
            }
        };

        look(10362, 9737, 10365, 9715, .5, 1.2, "s1");
        auto run = [&](bool old, const char* n)
        {
            double worst = 0, sum = 0;
            int steps = 0;
            glm::dvec2 last(0);
            glm::mat4 lm(0);
            for (int f = 0; f < 150; f++)
            {
                if (old) c->updateShadowSun();
                E.getPhysics(c->m_player).onGround = true;
                t.velocity = {};
                t.pos = {10362, c->heightAt(10362, 9737), 9737};
                g.run(1);
                glm::dmat4 m(c->m_shadowMaps->m_lightViewProjCascades[0]);
                auto& cp = E.getTransform(c->m_camera).pos;
                glm::dvec4 q = m * glm::dvec4(10365 - double(cp.x), c->heightAt(10365, 9715) - double(cp.y),
                                              9715 - double(cp.z), 1);
                glm::dvec2 u = glm::dvec2(q) * .5 * double(c->m_shadowMaps->m_shadowMapSize);
                glm::dvec2 fr = u - glm::floor(u);
                if (f > 20)
                {
                    glm::dvec2 d = glm::abs(fr - last);
                    d = glm::min(d, 1. - d);
                    double x = std::max(d.x, d.y);
                    worst = std::max(worst, x);
                    sum += x;
                    if (std::memcmp(&lm, &c->m_shadowMaps->m_lightViewProjCascades[0], 64)) steps++;
                }
                last = fr;
                lm = c->m_shadowMaps->m_lightViewProjCascades[0];
            }
            printf("  %s: shadow grid slides %.4f texels a frame on average, %.4f at most; light matrix changed in %d "
                   "of 129 frames\n",
                   n, sum / 129, worst, steps);
            return steps;
        };
        c->m_gameTimeOfDay = 9.501;
        g.run(1);
        int a = run(true, "sun every frame"), b = run(false, "sun once a minute");
        ck("shadows hold still between steps", b == 0 && a > 60);
        auto s0 = c->m_shadowSunDirection;
        c->m_gameTimeOfDay = 9.5165;
        g.run(1);
        bool same = s0 == c->m_shadowSunDirection;
        c->m_gameTimeOfDay = 9.5167;
        g.run(1);
        printf("  minute step turns the shadows by %.3f degrees\n",
               glm::degrees(std::acos(std::min(1.f, glm::dot(s0, c->m_shadowSunDirection)))));
        ck("moves on with the minute", same && s0 != c->m_shadowSunDirection);
        auto sky = c->m_astroState.sunDirection;
        wait(.5);
        ck("sun in the sky still moves smoothly", sky.x != c->m_astroState.sunDirection.x ||
                                                      sky.z != c->m_astroState.sunDirection.z ||
                                                      sky.y != c->m_astroState.sunDirection.y);
        c.reset();
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
