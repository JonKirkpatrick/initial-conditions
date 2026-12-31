/**
 * @file CameraHills.cpp
 * @brief Every camera has to stay smooth and keep its distance while the character crosses hilly country.
 */

#include "Harness.h"

const sf::Vector2u testWindow{640, 360};

int main(int, char** arguments)
{
    const std::string part = arguments[1]; // "near", "zoomed" out, or "uphill"
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& camera = c->m_played->m_followCamera;
        g.wait(1);
        c->becomeCharacter(0);
        g.wait(1);

        const auto start = E.getTransform(c->m_player).pos;
        std::vector<glm::vec2> hills;
        for (int i = -14; i < 14; i++)
            for (int j = -14; j < 14; j++)
            {
                const float x = start.x + i * 40, z = start.z + j * 40, level = c->normalAt(x, z).y;
                if (level > .85f && level < .95f && c->heightAt(x, z) > c->m_seaLevel + 4) hills.push_back({x, z});
            }
        ck("there are hills to cross", hills.size() >= 10);

        for (const float zoom : {1.f, 2.f})
            for (int style = 0; style < int(camera.styles.size()) && !hills.empty(); style++)
            {
                if (part != (zoom > 1 ? "zoomed" : "near")) continue;
                constexpr int PLACES = 6;
                camera.style = style;
                camera.scale = std::min(zoom, 30 / camera.styles[style].distance); // As far as the wheel goes
                const float distance = camera.styles[style].distance * camera.scale;
                float worst = 0, nearest = 1e9f, lowest = 1e9f;
                for (int k = 0; k < PLACES; k++)
                {
                    const glm::vec2 p = hills[k * hills.size() / PLACES];
                    const float turned = k * 2.4f, dt = k % 3 ? 1 / 60.f : 1 / 30.f;
                    auto& body = c->m_characters->m_physics.bodies()[E.getBall(c->m_played->m_character).body];
                    body.position = {p.x, c->heightAt(p.x, p.y) + .5, p.y};
                    body.velocity = {};
                    c->m_played->m_characterControl.reset({std::sin(turned), -std::cos(turned)});
                    c->sMovement(dt);
                    camera.m_tiltGoal = 0;
                    if (k % 2) camera.tilt(5); // Sunk as low as it will go
                    camera.place(c->m_ride->characterSubject(), glm::angleAxis(-turned, glm::vec3(0, 1, 0)));

                    auto& in = E.getInput(c->m_player);
                    in = CInput();
                    in.forward = true;
                    in.special = k % 2;
                    glm::vec3 last(0), before(0); // From what it looks at
                    for (float time = 0; time < 6; time += dt)
                    {
                        in.right = int(time / 1.5f) % 3 == 1;
                        in.left = int(time / 1.5f) % 3 == 2;
                        in.mouseDelta.x = 12 * std::sin(time * 1.5f) * dt * 60; // Winds along
                        c->sMovement(dt);
                        c->updateCamera(dt);
                        const glm::vec3 at = camera.position(), now = at - camera.m_focus;
                        if (time > 1)
                        {
                            worst = std::max(worst, glm::length(now - 2.f * last + before) / (dt * 60));
                            nearest = std::min(nearest, glm::length(now));
                            lowest = std::min(lowest, at.y - c->heightAt(at.x, at.z));
                        }
                        before = last;
                        last = now;
                    }
                }
                const std::string name = std::string(camera.styles[style].name) + (zoom > 1 ? ", zoomed out" : "");
                printf("  %s: worst jolt %.0f mm, never closer than %.1f m or lower than %.2f m\n", name.c_str(),
                       worst * 1000, nearest, lowest);
                ck(("no jolts, as an angle: " + name).c_str(), worst / distance < .006f);
                ck(("keeps its distance: " + name).c_str(), nearest > .75f * distance);
                ck(("stays above the ground: " + name).c_str(), lowest > .25f);
            }

        if (part != "uphill") return failures ? 1 : 0;

        // Hopping has to look the same as rolling, also uphill, where the ground rises between two landings
        camera.style = 0;
        camera.scale = 1;
        camera.m_tiltGoal = 0;
        glm::vec2 foot(0);
        float best = 1e9f;
        for (int i = -25; i < 25; i++)
            for (int j = -25; j < 25; j++)
            {
                const float x = start.x + i * 20, z = start.z + j * 20;
                if (c->heightAt(x, z) < c->m_seaLevel + 4) continue;
                float uneven = 0;
                for (int k = -5; k < 9; k++)
                    uneven += std::abs(c->heightAt(x, z - (k + 1) * 5) - c->heightAt(x, z - k * 5) - .75f);
                if (uneven < best) best = uneven, foot = {x, z};
            }
        float tilt[2]{};
        for (int rolls = 0; rolls < 2; rolls++)
        {
            auto& body = c->m_characters->m_physics.bodies()[E.getBall(c->m_played->m_character).body];
            body.position = {foot.x, c->heightAt(foot.x, foot.y) + .45, foot.y};
            body.velocity = body.spin = {};
            c->m_played->m_characterControl.reset({0, -1});
            c->sMovement(1 / 60.f);
            camera.place(c->m_ride->characterSubject(), glm::quat(1, 0, 0, 0));
            auto& in = E.getInput(c->m_player);
            in = CInput();
            in.forward = true;
            in.special = rolls;
            for (int i = 0; i < 180; i++)
            {
                c->sMovement(1 / 60.f);
                c->updateCamera(1 / 60.f);
                if (i >= 90) tilt[rolls] += glm::degrees(camera.m_pitch) / 90;
            }
        }
        printf("  uphill: tilted %.1f degrees hopping, %.1f rolling\n", tilt[0], tilt[1]);
        ck("looks the same hopping and rolling uphill", std::abs(tilt[0] - tilt[1]) < 3);
    }
    return failures ? 1 : 0;
}
