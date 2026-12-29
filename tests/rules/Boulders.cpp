/**
 * @file Boulders.cpp
 * @brief Boulders in their true shape: standing on them, bumping into them, and orbs that land and roll on them.
 */

#include "environment/OrbPhysics.h"
#include "environment/CollisionWorld.cpp"
#include <cstdio>
#include <random>
using namespace std;

int bad = 0;

void ck(const char* name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    bad += !ok;
}

const float X = 10400, Z = 9700;

/// A block 4 m wide and `high`, whose top is `inset` narrower on each side.
ModelCollider block(float high, float inset)
{
    const float t = 2 - inset;
    const glm::vec3 c[8] = {{-2, -.5f, -2}, {2, -.5f, -2}, {2, -.5f, 2}, {-2, -.5f, 2}, {-t, high, -t}, {t, high, -t}, {t, high, t}, {-t, high, t}};
    ModelCollider m;
    for (int i : {0, 1, 2, 0, 2, 3, 4, 7, 6, 4, 6, 5, 0, 4, 5, 0, 5, 1, 1, 5, 6, 1, 6, 2, 2, 6, 7, 2, 7, 3, 3, 7, 4, 3, 4, 0}) m.hull.push_back(c[i]);
    vector<glm::vec2> points;
    for (auto& p : c) points.push_back({p.x, p.z});
    m.outline = convexOutline(points);
    m.bottom  = -.5f;
    m.top     = high;
    return m;
}

ModelInstance at(float y = 0, float yaw = 0, float scale = 1, float stretch = 1)
{
    return ModelInstance::make({X, y, Z}, glm::angleAxis(yaw, glm::vec3(0, 1, 0)), scale, stretch);
}

OrbBody orb(double x, double y, double z, float r)
{
    OrbBody b;
    b.position    = {X + x, y, Z + z};
    b.radius      = b.groundRadius = r;
    b.inverseMass = 1 / (r * r);
    return b;
}

int main()
{
    {
        CollisionWorld w;
        w.addProp(block(2, .5f), at(10));
        const auto top = w.topAt({X + .3f, Z}, 12.1f);
        ck("its top carries whoever is on it", top && abs(top->height - 12) < .002f && top->normal.y > .999f);
        const auto side = w.topAt({X + 1.75f, Z}, 11);
        ck("its sides are where they look", side && abs(side->height - 10.75f) < .01f && side->normal.x > .8f);
        ck("beside it there is nothing", !w.topAt({X + 2.1f, Z}, 20));
        ck("nobody below is lifted onto it", !w.topAt({X, Z}, 11.4f) && w.topAt({X, Z}, 11.6f));
        ck("removing it takes the top away", (w.removeProp(0), !w.topAt({X, Z}, 20)));
    }
    {
        // Against points spread over the real surface, for turned, scaled and stretched ones
        CollisionWorld w;
        const auto shape = block(1.5f, .8f);
        const auto place = at(3, .7f, 1.6f, 1.3f);
        w.addProp(shape, place);
        mt19937 random(3);
        uniform_real_distribution<float> share(0, 1);
        float worst = 0;
        int   seen = 0;
        for (int i = 0; i < 4000; i++)
        {
            const size_t f = 3 * (random() % (shape.hull.size() / 3));
            float a = share(random), b = share(random);
            if (a + b > 1) a = 1 - a, b = 1 - b;
            glm::vec3 p = shape.hull[f] + a * (shape.hull[f + 1] - shape.hull[f]) + b * (shape.hull[f + 2] - shape.hull[f]);
            const glm::vec3 n = glm::cross(shape.hull[f + 1] - shape.hull[f], shape.hull[f + 2] - shape.hull[f]);
            if (n.y < .1f) continue;
            p = glm::vec3(X, 3, Z) + glm::angleAxis(.7f, glm::vec3(0, 1, 0)) * (glm::vec3(p.x * 1.3f, p.y, p.z) * 1.6f);
            const auto top = w.topAt({p.x, p.z}, 100);
            if (!top) continue; // On the very edge
            seen++;
            worst = max(worst, abs(top->height - p.y));
        }
        printf("  %d points, the worst %.4f m off\n", seen, worst);
        ck("turned, scaled and stretched as it is drawn", seen > 1500 && worst < .02f);
    }
    {
        CollisionWorld w;
        w.addProp(block(2, .1f), at());
        glm::vec3 v(5, 0, 0);
        auto end = w.slide({X - 4, Z}, {X + 4, Z}, 1.6f, {.4f, 0, 1.8f}, v);
        printf("  walking into it ends %.2f m from the middle\n", X - end.x);
        ck("walking into its side stops", X - end.x > 2.2f && X - end.x < 2.5f && abs(v.x) < .1f);
        v = {5, 0, 0};
        end = w.slide({X - 1, Z}, {X + 1, Z}, .4f, {.4f, 2, 3.8f}, v);
        ck("walking on top is free", abs(end.x - X - 1) < .01f && v.x == 5);
        v = {5, 0, 0};
        end = w.slide({X - 4, Z}, {X + 4, Z}, 1.6f, {.4f, 1.6f, 3.4f}, v);
        ck("and so is a step up", abs(end.x - X - 4) < .01f);
        v = {5, 0, 3};
        end = w.slide({X - 3, Z}, {X, Z + 1.8f}, .6f, {.4f, 0, 1.8f}, v);
        ck("one slides along its side", end.y - Z > 1.5f && X - end.x > 2.2f);
    }
    const auto ground = [](float, float) { return OrbPhysics::Ground{0, {0, 1, 0}}; };
    const OrbPhysics::Player nobody{{0, -1000, 0}, .65f, 1.95f};
    const auto run = [&](OrbPhysics& o, const CollisionWorld& w, float seconds) { for (int i = 0; i < seconds * 60; i++) o.update(1 / 60.f, ground, w, nobody); };
    {
        CollisionWorld w;
        w.addProp(block(2, .3f), at());
        OrbPhysics o;
        o.add(orb(.4, 6, .3, .4f));
        run(o, w, 8);
        printf("  it rests at %.3f m\n", o.bodies()[0].position.y);
        ck("an orb dropped on it stays there", abs(o.bodies()[0].position.y - 2.4) < .02);
        ck("and goes to sleep", o.bodies()[0].asleep);

        OrbPhysics fast;
        auto b = orb(-1, 60, .5, .35f);
        b.velocity.y = -30;
        fast.add(b);
        bool through = false;
        for (int i = 0; i < 600; i++)
        {
            fast.update(1 / 60.f, ground, w, nobody);
            const auto p = fast.bodies()[0].position - glm::dvec3(X, 0, Z);
            through |= max(abs(p.x), abs(p.z)) < 1.6 && p.y < 2;
        }
        ck("one that falls fast does not go through", !through);

        OrbPhysics rolls;
        b = orb(-6, .4, 0, .4f);
        b.velocity.x = 6;
        rolls.add(b);
        double furthest = -9;
        for (int i = 0; i < 300; i++) rolls.update(1 / 60.f, ground, w, nobody), furthest = max(furthest, rolls.bodies()[0].position.x - X);
        printf("  one that rolls against it gets to %.2f m\n", furthest);
        ck("one that rolls against it bounces off", furthest < -2.2 && rolls.bodies()[0].position.x - X < -2.5);
    }
    {
        // Down onto a ridge or a corner: always out of it, and never into the ground
        CollisionWorld w;
        w.addProp(block(1.5f, 1.2f), at(0, .4f));
        OrbPhysics o;
        mt19937 random(8);
        uniform_real_distribution<double> way(-2.4, 2.4);
        for (int i = 0; i < 40; i++) o.add(orb(way(random), 3 + i, way(random), .3f));
        run(o, w, 12);
        bool sound = true;
        for (auto& b : o.bodies())
        {
            sound &= b.position.y > .25 && b.position.y < 6;
            w.forEachPropContact(b.position, b.radius, [&](const glm::vec3&, float depth, float) { sound &= depth < .05f; });
        }
        ck("a heap of orbs ends up on it and around it", sound);
    }
    return bad != 0;
}
