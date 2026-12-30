/**
 * @file HareHops.cpp
 * @brief What a hare does and where its feet go: hopping, turning, fleeing and sitting, on slopes and at several frame rates.
 */

#include "environment/Hare.h"
#include "environment/Heading.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <string>
using namespace std;

int bad = 0;

void ck(const string& name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name.c_str());
    bad += !ok;
}

/// As in hare.glb.
Hare::Frame frame()
{
    Hare::Frame f;
    f.joints[Hare::Rump]  = {0, 0.40f, 0.06f};
    f.joints[Hare::Chest] = {0, 0.42f, 0.04f};
    f.joints[Hare::Head]  = {0, 0.56f, -0.27f};
    f.joints[Hare::Tail]  = {0, 0.42f, 0.47f};
    for (int side = 0; side < 2; ++side)
    {
        const float s = side == 0 ? -1 : 1;
        f.joints[Hare::EarL + side]   = {s * 0.085f, 0.80f, -0.33f};
        f.joints[Hare::ThighL + side] = {s * 0.205f, 0.37f, 0.22f};
        f.joints[Hare::ShinL + side]  = {s * 0.235f, 0.25f, 0.03f};
        f.joints[Hare::FootL + side]  = {s * 0.225f, 0.085f, 0.27f};
        f.joints[Hare::ArmL + side]   = {s * 0.125f, 0.35f, -0.17f};
        f.joints[Hare::HandL + side]  = {s * 0.140f, 0.20f, -0.09f};
    }
    f.eye = {0.158f, 0.70f, -0.455f};
    f.toe = {0.225f, 0.0f, -0.085f};
    f.paw = {0.140f, 0.03f, -0.21f};
    return f;
}

struct Try
{
    float fps;
    Hare::World world;
    Hare h;
    float slip = 0, sunk = 0, lifted = 0, loose = 0, jerk = 0, fastest = 0, way = 0;
    int landed = 0, downAtOnce = 0;
    bool finite = true, kneesAhead = true;
    glm::vec3 lastBody{0};
    bool first = true;

    Try(float fps, function<float(float, float)> land, unsigned seed = 1, float sea = -1e9f)
        : fps(fps), world{land, {}, sea, {}}, h(frame(), {}, {0, 0}, {0, -1}, seed, world)
    {
    }

    /// The tip of a hind foot or the middle of a front paw, as drawn.
    glm::vec3 drawn(int paw) const
    {
        const auto& f = h.m_frame;
        const auto& j = h.joints()[(paw < 2 ? Hare::FootL : Hare::HandL) + paw % 2];
        const glm::vec3 end = paw < 2 ? f.toe - f.joints[Hare::FootR] : f.paw - f.joints[Hare::HandR];
        return j.position + j.rotation * (paw < 2 ? glm::vec3((paw % 2 ? 1 : -1) * end.x, end.y, end.z) : glm::vec3(0, end.y, end.z));
    }

    void go(float seconds, function<void(Try&)> each = {})
    {
        for (int i = 0; i < int(seconds * fps); ++i)
        {
            const auto before = h.m_paws;
            const glm::vec3 from = h.position();
            h.update(world, 1 / fps);
            if (each) each(*this);
            way += glm::distance(from, h.position());
            fastest = max(fastest, glm::distance(from, h.position()) * fps);
            for (int p = 0; p < 4; ++p)
            {
                const auto& paw = h.m_paws[p];
                if (before[p].isDown && paw.isDown) slip = max(slip, glm::distance(before[p].place, paw.place));
                landed += paw.isDown && !before[p].isDown;
                const float ground = world.height(paw.place.x, paw.place.z);
                sunk = max(sunk, ground - paw.place.y);
                if (paw.isDown)
                {
                    lifted = max(lifted, paw.place.y - ground);
                    // How far the leg falls short of where the foot stands
                    glm::vec3 off = drawn(p) - paw.place;
                    off.y = 0;
                    loose = max(loose, glm::length(off));
                }
            }
            for (const auto& j : h.joints())
                finite &= isfinite(j.position.x + j.position.y + j.position.z + j.rotation.x + j.rotation.w) && abs(glm::length(j.rotation) - 1) < 1e-3f;
            const auto body = h.joints()[Hare::Rump].position;
            if (!first) jerk = max(jerk, glm::distance(body, lastBody) * fps);
            first = false, lastBody = body;
        }
    }
};

float flat(float, float) { return 0; }

int main()
{
    char text[200];

    // Hops across a field
    for (float fps : {20.f, 60.f, 144.f})
    {
        Try t(fps, flat);
        t.h.m_wait = 100;
        t.h.goTo({4, -9});
        t.go(9);
        const float off = glm::distance(Heading::flat(t.h.position()), glm::vec2(4, -9));
        printf("  %.0f fps: ended %.2f m off, slip %.3f, loose %.3f, sunk %.3f, body %.1f m/s, fastest %.1f, %d steps\n", fps, off, t.slip, t.loose, t.sunk, t.jerk, t.fastest, t.landed);
        snprintf(text, sizeof text, "%.0f fps: gets where it is going", fps);
        ck(text, off < 1.0f);
        ck("  and sits down there", !t.h.isHopping());
        ck("  its feet do not slip, sink or hover", t.slip < 0.001f && t.sunk < 0.001f && t.lifted < 0.03f);
        ck("  its legs reach its feet", t.loose < 0.06f);
        ck("  its body moves smoothly", t.finite && t.jerk < 5);
    }

    // Up, down and across slopes
    for (glm::vec2 to : {glm::vec2(0, -9), glm::vec2(0, 9), glm::vec2(9, 0)})
    {
        Try t(60, [](float x, float z) { return -0.4f * z + 0.05f * sin(x * 2); });
        t.h.m_wait = 100;
        t.h.goTo(to);
        t.go(10);
        printf("  slope to %.0f %.0f: loose %.3f, sunk %.3f, slip %.3f, %.2f m off\n", to.x, to.y, t.loose, t.sunk, t.slip, glm::distance(Heading::flat(t.h.position()), to));
        ck("on a slope it gets there on its feet", glm::distance(Heading::flat(t.h.position()), to) < 1.2f && t.loose < 0.09f && t.sunk < 0.001f && t.slip < 0.001f);
    }

    // At rest it looks as it was modelled
    {
        Try t(60, flat);
        t.h.m_wait = 100;
        t.h.m_age = 0;
        t.go(2);
        float off = 0;
        for (int p = 0; p < Hare::PART_COUNT; ++p) off = max(off, glm::distance(t.h.joints()[p].position, frame().joints[p]));
        printf("  joints are %.3f m from the model\n", off);
        ck("sitting, it is close to how it was modelled", off < 0.14f && t.way == 0);
    }

    // Someone comes along
    {
        Try t(60, flat);
        t.h.m_wait = 100;
        t.world.threat = glm::vec3(0, 0, 10);
        t.go(1);
        ck("it watches someone who is some way off", t.h.doing() == Hare::Doing::Watching && !t.h.isHopping());
        t.world.threat = glm::vec3(0, 0, 4);
        t.go(0.5f);
        ck("it runs when they come close", t.h.doing() == Hare::Doing::Fleeing && t.h.isHopping());
        t.go(8);
        const float away = glm::distance(Heading::flat(t.h.position()), glm::vec2(0, 4));
        printf("  fled %.1f m at up to %.1f m/s, slip %.3f, loose %.3f, body %.1f m/s\n", away, t.fastest, t.slip, t.loose, t.jerk);
        ck("until it is safe", away > 24 && away < 45 && !t.h.isHopping());
        ck("faster than someone walks", t.fastest > 4.5f && t.fastest < 9);
        ck("its feet keep up", t.slip < 0.001f && t.sunk < 0.001f && t.loose < 0.10f);
    }
    // Chased from all sides, it turns quickly
    {
        Try t(60, flat, 5);
        t.go(30, [](Try& t) { const float a = floor(t.h.m_age) * 2.1f; t.world.threat = t.h.position() + glm::vec3(cos(a) * 3, 0, sin(a) * 3); });
        printf("  chased about for %.0f m, slip %.3f, loose %.3f\n", t.way, t.slip, t.loose);
        ck("chased about, it stays in one piece", t.finite && t.slip < 0.001f && t.way > 60);
    }

    // Left alone for a while, with the sea on one side
    {
        int moved = 0, wet = 0, wild = 0, grazed = 0;
        float loose = 0, slip = 0;
        for (unsigned seed = 1; seed <= 20; ++seed)
        {
            Try t(30, [](float x, float) { return x * 0.15f; }, seed, -0.6f);
            t.go(120, [&](Try& t)
            {
                const auto at = Heading::flat(t.h.position());
                wet    += t.h.position().y < -0.6f;
                wild   += glm::length(at) > t.h.habits.roams + 2;
                grazed += t.h.doing() == Hare::Doing::Grazing;
            });
            moved += t.way > 5;
            loose = max(loose, t.loose), slip = max(slip, t.slip);
        }
        printf("  %d of 20 moved, grazing %.0f%% of the time, loose %.3f, slip %.3f\n", moved, grazed / (20 * 120 * 30.f) * 100, loose, slip);
        printf("  %d frames wet, %d too far away\n", wet, wild);
        ck("left alone, they hop about and graze", moved >= 18 && grazed > 0);
        ck("they stay out of the sea and near home", wet == 0 && wild == 0);
        ck("on their feet all the while", slip < 0.001f && loose < 0.09f);
    }
    // Driven towards the sea
    {
        int wet = 0;
        for (unsigned seed = 1; seed <= 20; ++seed)
        {
            Try t(60, [](float x, float) { return x * 0.15f; }, seed, -1.5f);
            t.go(15, [&](Try& t) { t.world.threat = t.h.position() + glm::vec3(4, 0, 0); wet += t.h.position().y < -1.5f; });
        }
        ck("nobody can drive one into the sea", wet == 0);
    }

    // A wall across its way
    {
        Try t(60, flat);
        t.world.slide = [](glm::vec2 from, glm::vec2 to, float) { return glm::vec2(to.x, max(to.y, -3.f)); };
        t.h.m_wait = 100;
        t.h.goTo({0, -9});
        t.go(12);
        ck("it gives up at a wall", !t.h.isHopping() && t.h.position().z >= -3.01f && t.finite);
    }
    printf("%d failed\n", bad);
    return bad != 0;
}
