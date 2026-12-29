/**
 * @file Gates.cpp
 * @brief Opening and shutting gates, with players and orbs in the way.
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
        auto& in = E.getInput(c->m_player);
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

        auto step = [&](float sec)
        {
            for (int i = 0; i < sec * 60; i++) c->sMovement(1 / 60.f);
        };
        auto stand = [&](double x, double z, double tx, double tz)
        {
            t.pos = {float(x), c->heightAt(x, z), float(z)};
            t.velocity = {};
            t.setRotation(0, glm::degrees(std::atan2(-(tx - x), -(tz - z))), 0);
        };
        auto E_ = [&]
        {
            g.act(InputAction::Interact);
            g.currentScene()->doAction(Action(std::string(InputAction::Interact), "END"));
        };
        auto walk = [&](float sec)
        {
            for (int i = 0; i < sec * 60; i++)
            {
                in.forward = true;
                c->sMovement(1 / 60.f);
            }
            in.forward = false;
        };
        ck("two gates", c->m_gates->m_gates.size() == 2);
        for (auto& G : c->m_gates->m_gates)
        {
            bool R = G.length > 3;
            const char* n = R ? "paddock" : "yard";
            auto d = directionOf(G.closedYaw);
            glm::vec2 h(G.hinge.x, G.hinge.z), mid = h + d * (R ? 2.05f : .785f), back = directionOf(G.closedYaw - 90);
            auto at = [&](float along, float b)
            {
                return mid + d * along + back * b;
            };
            // clear orbs out of the way
            auto& B = c->m_orbs->m_orbPhysics.bodies();
            auto clear = [&]
            {
                for (auto& b : B)
                    if (glm::distance(glm::vec2(b.position.x, b.position.z), mid) < 12)
                        b.position.y += 300, b.previous = b.position;
            };
            clear();
            auto time = [&]
            {
                int f = 0;
                while (G.angle != G.target && f < 900)
                {
                    c->sMovement(1 / 60.f);
                    f++;
                }
                return f / 60.f;
            };
            auto tip = [&]
            {
                return h + directionOf(G.closedYaw - G.angle) * G.length * .7f;
            };
            // from the front, looking at the open leaf
            auto p = at(0, -1.0f);
            stand(p.x, p.y, tip().x, tip().y);
            auto away = at(0, -20);
            stand(p.x, p.y, away.x, away.y);
            E_();
            bool ignored = G.target == 80;
            p = at(0, -9);
            stand(p.x, p.y, mid.x, mid.y);
            E_();
            ignored &= G.target == 80;
            ck("E does nothing out of reach or looking away", ignored);
            p = at(R ? -1.2 : 0, -.8f);
            stand(p.x, p.y, tip().x, tip().y);
            E_();
            bool shuts = G.target == 0;
            float T = time();
            printf("  %s: from 80 shut in %.1f s\n", n, T);
            ck("E shuts the open gate", shuts && G.angle == 0);
            p = at(0, -2.2f);
            stand(p.x, p.y, mid.x, mid.y);
            walk(3);
            float b = glm::dot(glm::vec2(t.pos.x, t.pos.z) - mid, back);
            printf("  walking at it shut stops at %.2f m\n", b);
            ck("shut gate blocks", b < -.6);
            E_();
            float to = G.target;
            T = time();
            walk(3);
            b = glm::dot(glm::vec2(t.pos.x, t.pos.z) - mid, back);
            printf("  from the front opens to %.0f in %.1f s, then walks to %.2f\n", to, T, b);
            ck("opens away from the front, lets through", to == 90 && b > 1);
            // close from the back, reopen from the back
            p = at(0, 2.0f);
            stand(p.x, p.y, tip().x, tip().y);
            E_();
            ck("E shuts it from the other side", G.target == 0);
            p = at(0, 7);
            stand(p.x, p.y, mid.x, mid.y);
            time();
            p = at(0, 2.2f);
            stand(p.x, p.y, mid.x, mid.y);
            E_();
            to = G.target;
            time();
            walk(3);
            b = glm::dot(glm::vec2(t.pos.x, t.pos.z) - mid, back);
            ck("opens away from the back, lets through", to == -90 && b < -1);
            {
                auto v = at(R ? 1 : .5, R ? 6 : 3.5);
                look(v.x, v.y, mid.x, mid.y, 0, .9, R ? "o2" : "o1");
            }
            // player in the gateway while it shuts
            G.target = 0;
            p = at(0, 0);
            stand(p.x, p.y, at(0, 5).x, at(0, 5).y);
            step(5);
            float stuck = G.angle;
            auto q = glm::vec2(t.pos.x, t.pos.z);
            float moved = glm::distance(q, p);
            p = at(0, 6);
            stand(p.x, p.y, mid.x, mid.y);
            time();
            printf("  with the player in the gateway waits at %.0f degrees, player moved %.2f m, then shuts to %.0f\n",
                   stuck, moved, G.angle);
            ck("waits for the player, then shuts", std::abs(stuck) > 5 && moved < .05 && G.angle == 0);
            // orbs in the way
            int id = -1;
            for (float want : {.5f, 1.4f})
            {
                if (want > 1 && !R) continue;
                float best = 9;
                for (int i = 0; i < (int)B.size(); i++)
                    if (E.getTag(B[i].owner) == "orb" && std::abs(B[i].radius - want) < best)
                        best = std::abs(B[i].radius - want), id = i;
                auto o = h + directionOf(G.closedYaw - 40) * G.length * .75f;
                double rad = B[id].radius;
                c->m_orbs->m_orbPhysics.releaseAttitude(id);
                B[id].position = B[id].previous = {o.x, c->heightAt(o.x, o.y) + rad, o.y};
                B[id].velocity = {};
                B[id].spin = {};
                B[id].asleep = true;
                G.target = 90;
                int thru = 0;
                float deepest = 0, fast = 0;
                for (int f = 0; f < 360; f++)
                {
                    c->sMovement(1 / 60.f);
                    auto l = directionOf(G.closedYaw - G.angle);
                    glm::vec2 r = glm::vec2(B[id].position.x, B[id].position.z) - h;
                    float along = glm::dot(r, l), side = glm::dot(r, directionOf(G.closedYaw - G.angle - 90));
                    if (along > 0 && along < G.length && glm::length(r) < G.length && side < 0) thru++;
                    for (auto x : G.shapes)
                        deepest = std::max(deepest, c->m_collision.overlap(x, glm::vec3(B[id].position), B[id].radius));
                    fast = std::max(fast, glm::length(B[id].velocity));
                }
                auto o2 = glm::vec2(B[id].position.x, B[id].position.z);
                printf("  sleeping orb of %.2f m pushed %.1f m, top speed %.1f, deepest overlap %.3f, gate at %.0f\n",
                       rad, glm::distance(o, o2), fast, deepest, G.angle);
                ck("gate pushes an orb aside", thru == 0 && glm::distance(o, o2) > .3 && deepest < .15 && fast < 9);
                G.target = 0;
                clear();
                time();
            }
            // orb wedged in the gateway: held against the latch post
            G.target = 90;
            time();
            {
                auto o = at(R ? 1.55f : .3f, 0);
                double rad = B[id].radius;
                for (int f = 0; f < 300; f++)
                {
                    if (!f) G.target = 0;
                    B[id].position = B[id].previous = {o.x, c->heightAt(o.x, o.y) + rad, o.y};
                    B[id].velocity = {};
                    c->sMovement(1 / 60.f);
                }
                float held = G.angle;
                clear();
                time();
                printf("  orb held in the gateway stops it at %.0f, then it shuts to %.0f\n", held, G.angle);
                ck("waits for a stuck orb, then shuts", held > 1 && G.angle == 0);
            }
            // half way, change of mind
            p = at(0, -2.2f);
            stand(p.x, p.y, mid.x, mid.y);
            E_();
            step(.5);
            float half = G.angle;
            stand(p.x, p.y, tip().x, tip().y);
            E_();
            step(.1);
            bool back1 = G.target == 0;
            E_();
            ck("can be turned round half way", half > 2 && back1 && G.target == 90);
            time();
            G.target = 80;
            time();
        }
        {
            wait(.5);
            c->m_gates->m_gates[0].target = 0;
            sf::Clock k;
            for (int i = 0; i < 200; i++)
            {
                c->m_gates->m_gates[0].target = c->m_gates->m_gates[0].target == 0 && c->m_gates->m_gates[0].angle == 0 ? 90
                                       : c->m_gates->m_gates[0].angle == 90                           ? 0
                                                                                             : c->m_gates->m_gates[0].target;
                c->updateGates(1 / 60.f);
            }
            printf("  a swinging gate costs %.3f ms a frame\n", k.getElapsedTime().asMicroseconds() / 200000.);
        }
        c.reset();
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
