/**
 * @file Fences.cpp
 * @brief Fences meet the ground, and only gates lead out of them.
 */

#include "Harness.h"

const sf::Vector2u testWindow{960, 540};

int main(int argc, char** argv)
{
    const int half = argc > 1 ? atoi(argv[1]) : 0; // Which half of the walks at the fences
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
        look(10422, 9701, 10440, 9709, 0, .6, "r1");
        look(10362, 9737, 10365, 9715, .5, 1.2, "r2");
        look(10398, 9726, 10384, 9706, 1, .8, "r3");
        look(10396, 9701, 10391, 9697, .2, .6, "r4");
        size_t waiting = 0;
        for (auto& gr : c->m_placedProps->m_propGroups) waiting += gr.waiting.size();
        ck("every piece stands", waiting == 0);
        // posts against ground: both ends of each slanted piece
        float worst = 0;
        int slanted = 0;
        float steep = 0;
        for (auto& gr : c->m_placedProps->m_propGroups)
            for (auto& i : gr.placed)
            {
                if (i.stretchAndRise.x == 1 && i.stretchAndRise.y == 0) continue;
                slanted++;
                float len = 0;
                for (auto& s : gr.model->colliders())
                    for (auto& q : s.outline) len = std::max(len, q.x);
                len = std::round(len);
                glm::quat q(i.rotation.w, i.rotation.x, i.rotation.y, i.rotation.z);
                glm::vec3 e = glm::vec3(i.positionAndScale) +
                              q * glm::vec3(len * i.stretchAndRise.x, len * i.stretchAndRise.y, 0);
                worst = std::max(worst, std::abs(e.y - c->heightAt(e.x, e.z)));
                steep = std::max(steep, std::abs(i.stretchAndRise.y));
            }
        printf("  %d slanted pieces, steepest %.0f%%, ends within %.3f m of the ground\n", slanted, steep * 100, worst);
        ck("fence ends meet the ground", slanted > 40 && worst < .03);

        // try to walk out of each pen in every direction
        struct Pen
        {
            double x, z;
            std::vector<glm::dvec2> p;
            glm::dvec2 gate;
        };

        Pen pens[] = {
            {10443, 9710, {{10436, 9705}, {10447, 9703}, {10452, 9709}, {10450, 9717}, {10436, 9717}}, {10436, 9711}},
            {10368, 9702, {{10346, 9688}, {10386, 9684}, {10392, 9702}, {10384, 9721}, {10346, 9721}}, {10362, 9721}}};
        auto inside = [](Pen& P, double x, double z)
        {
            bool in = false;
            for (size_t i = 0, j = P.p.size() - 1; i < P.p.size(); j = i++)
                if ((P.p[i].y > z) != (P.p[j].y > z) &&
                    x < (P.p[j].x - P.p[i].x) * (z - P.p[i].y) / (P.p[j].y - P.p[i].y) + P.p[i].x)
                    in = !in;
            return in;
        };

        for (auto& P : pens)
        {
            int tries = 0, out = 0, wrong = 0;
            size_t m = P.p.size();
            for (size_t e = 0; e < m; e++)
            {
                auto A = P.p[e], B = P.p[(e + 1) % m];
                auto d = glm::normalize(B - A);
                glm::dvec2 o(d.y, -d.x);
                double L = glm::length(B - A);
                for (double s = 1; s < L; s += 2.3)
                {
                    auto q = A + d * s - o * 2.0;
                    if (!inside(P, q.x, q.y)) continue;
                    tries++;
                    if (tries % 2 != half) continue;
                    double turn = (tries % 3 - 1) * 35.0;
                    t.pos = {float(q.x), c->heightAt(q.x, q.y), float(q.y)};
                    t.velocity = {};
                    t.setRotation(0, glm::degrees(std::atan2(-o.x, -o.y)) + turn, 0);
                    for (int i = 0; i < 150; i++)
                    {
                        in.forward = true;
                        c->sMovement(1 / 60.f);
                        if (!inside(P, t.pos.x, t.pos.z))
                        {
                            out++;
                            if (glm::distance(glm::dvec2(t.pos.x, t.pos.z), P.gate) > 3) wrong++;
                            break;
                        }
                    }
                    in.forward = false;
                }
            }
            printf("  of %d walks at the fence %d lead out, %d not through the gate\n", tries, out, wrong);
            ck("only the gate lets the player out", wrong == 0 && tries > 15);
        }
        // orbs against the sloping side of the paddock
        {
            int thru = 0;
            std::vector<int> ids;
            for (int i = 0; i < (int)c->m_orbs->m_orbPhysics.bodies().size() && ids.size() < 6; i++)
            {
                auto& b = c->m_orbs->m_orbPhysics.bodies()[i];
                if (E.getTag(b.owner) == "orb" && b.radius < .7 && b.radius > .3) ids.push_back(i);
            }
            int k = 0;
            for (int i : ids)
            {
                auto& b = c->m_orbs->m_orbPhysics.bodies()[i];
                double z = 9708 - k++ * 4;
                c->m_orbs->m_orbPhysics.pushOff(i, {0, 0, 0});
                b.position = b.previous = {10348, c->heightAt(10348, z) + b.radius, z};
                b.holdsAttitude = false;
                b.velocity = {-4, 0, 0};
            }
            for (int f = 0; f < 120; f++)
            {
                c->updateOrbPhysics(1 / 60.f);
                for (int i : ids)
                    if (c->m_orbs->m_orbPhysics.bodies()[i].position.x < 10346) thru++;
            }
            ck("orbs bounce off a sloping fence", ids.size() == 6 && thru == 0);
        }
        c.reset();
        ck("no OpenGL errors on any frame", glErrs == 0);
    }
    return failures != 0;
}
