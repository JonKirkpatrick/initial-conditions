/**
 * @file QuadrupedWalk.cpp
 * @brief What deer, bison, foxes and the other four-legged ones do and where their feet go, with the real models and settings.
 *
 * Its argument is the folder with animals.json and models.
 */

#include "environment/Heading.h"
#include "environment/Quadruped.h"
#include <cmath>
#include <cstdio>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string>
using namespace std;
using nlohmann::json;

int bad = 0;

void ck(const string& name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name.c_str());
    bad += !ok;
}

/// Where the parts are in a .glb, without a window to load it with.
Quadruped::Frame frameOf(const string& path, int& found)
{
    ifstream file(path, ios::binary);
    uint32_t head[5]{};
    file.read(reinterpret_cast<char*>(head), sizeof head);
    string text(head[3], ' ');
    file.read(text.data(), text.size());
    Quadruped::Frame f;
    found = 0;
    for (const json& node : json::parse(text).at("nodes"))
    {
        glm::vec3 at{0};
        if (node.contains("translation")) for (int i = 0; i < 3; ++i) at[i] = node["translation"][i];
        const string name = node.at("name");
        for (int p = 0; p < Quadruped::PART_COUNT; ++p)
            if (name == Quadruped::PART_NAMES[p]) f.joints[p] = at, ++found;
        if (name == "eye") f.eye = at, ++found;
        if (name == "toe") f.toe = at, ++found;
        if (name == "paw") f.paw = at, ++found;
    }
    return f;
}

struct Kind { string name; Quadruped::Frame frame; Quadruped::Settings legs; Animal::Habits habits; };

struct Try
{
    float fps;
    Animal::World world;
    Quadruped q;
    float slip = 0, sunk = 0, loose = 0, jerk = 0, fastest = 0, way = 0, jump = 0;
    int landed = 0;
    bool finite = true, first = true;
    glm::vec3 lastBody{0};
    array<glm::vec3, 4> lastFeet{};

    Try(const Kind& k, float fps, function<float(float, float)> land, unsigned seed = 1, float sea = -1e9f)
        : fps(fps), world{land, {}, sea, {}}, q(k.frame, k.legs, k.habits, {0, 0}, {0, -1}, seed, world) {}

    /// Where a foot touches the ground, as drawn.
    glm::vec3 drawn(int leg) const
    {
        const auto& f = q.m_frame;
        const int part = (leg < 2 ? Quadruped::FootL : Quadruped::HandL) + leg % 2;
        glm::vec3 tip = leg < 2 ? f.toe : f.paw;
        if (leg % 2 == 0) tip.x = -tip.x;
        return q.joints()[part].position + q.joints()[part].rotation * (tip - f.joints[part]);
    }

    void go(float seconds, function<void(Try&)> each = {})
    {
        for (int i = 0; i < int(seconds * fps); ++i)
        {
            const auto before = q.m_legs;
            const glm::vec3 from = q.position();
            q.update(world, 1 / fps);
            if (each) each(*this);
            way += glm::distance(from, q.position());
            fastest = max(fastest, glm::distance(from, q.position()) * fps);
            for (int l = 0; l < 4; ++l)
            {
                const auto& leg = q.m_legs[l];
                if (before[l].isDown && leg.isDown) slip = max(slip, glm::distance(before[l].place, leg.place));
                landed += leg.isDown && !before[l].isDown;
                sunk = max(sunk, world.height(leg.place.x, leg.place.z) - leg.place.y);
                if (leg.isDown) loose = max(loose, glm::distance(drawn(l), leg.place));
                if (!first) jump = max(jump, glm::distance(leg.place, lastFeet[l]) * fps);
                lastFeet[l] = leg.place;
            }
            for (const auto& j : q.joints())
                finite &= isfinite(j.position.x + j.position.y + j.position.z + j.rotation.x + j.rotation.w) && abs(glm::length(j.rotation) - 1) < 1e-3f;
            const auto body = q.joints()[Quadruped::Rump].position;
            if (!first) jerk = max(jerk, glm::distance(body, lastBody) * fps);
            first = false, lastBody = body;
        }
    }
};

float flat(float, float) { return 0; }

/// Keeps it where it gets to.
void stay(Try& t) { if (t.q.doing() != Animal::Doing::Going) t.q.m_wait = 100; }

int main(int argc, char** argv)
{
    const string bin = argc > 1 ? argv[1] : "bin";
    vector<Kind> kinds;
    for (const json& e : json::parse(ifstream(bin + "/animals.json")))
    {
        if (e.value("moves", "") != "walks") continue;
        Kind k;
        k.name = e.at("name");
        string file = k.name;
        file[0] = tolower(file[0]);
        int found = 0;
        k.frame = frameOf(bin + "/models/" + file + ".glb", found);
        ck(k.name + " has every part", found == Quadruped::PART_COUNT + 3);
        const json &l = e.at("legs"), &h = e.at("habits");
        auto& s = k.legs;
        s.walkSpeed = l.at("walkSpeed"), s.walkTime = l.at("walkTime"), s.runSpeed = l.at("runSpeed"), s.runTime = l.at("runTime");
        s.turnSpeed = l.at("turnSpeed"), s.gains = l.at("gains"), s.bounds = l.at("bounds"), s.neckDown = l.at("neckDown");
        s.headDown = l.at("headDown"), s.neckUp = l.at("neckUp"), s.radius = l.at("radius"), s.height = l.at("height");
        s.flatFeet = l.value("flatFeet", false);
        auto& b = k.habits;
        b.notices = h.at("notices"), b.scares = h.at("scares"), b.safe = h.at("safe"), b.roams = h.at("roams");
        b.nearest = h.at("nearest"), b.furthest = h.at("furthest"), b.grazes = h.at("grazes");
        kinds.push_back(k);
    }
    ck("there are thirteen of them", kinds.size() == 13);

    for (const Kind& k : kinds)
    {
        printf("--- %s\n", k.name.c_str());
        // Walks across a field
        for (float fps : {20.f, 60.f, 144.f})
        {
            Try t(k, fps, flat);
            t.q.m_wait = 100;
            t.q.goTo({5, -11});
            t.go(max(17.f, 6 + 12.1f / k.legs.walkSpeed), stay); // Small ones take their time
            const float off = glm::distance(Heading::flat(t.q.position()), glm::vec2(5, -11));
            printf("  %.0f fps: ended %.2f m off, slip %.3f, loose %.3f, body %.1f m/s, feet %.1f m/s, %d steps\n", fps, off, t.slip, t.loose, t.jerk, t.jump, t.landed);
            ck("it gets there and stands", off < 1.6f && t.q.speed() == 0);
            ck("  its feet do not slip or sink", t.slip < 0.001f && t.sunk < 0.001f);
            ck("  its legs reach its feet", t.finite && t.loose < 0.05f);
            ck("  its body moves smoothly", t.jerk < 2.5f * k.legs.walkSpeed);
        }

        // Up, down and across a slope
        for (glm::vec2 to : {glm::vec2(0, -10), glm::vec2(0, 10), glm::vec2(10, 0)})
        {
            Try t(k, 60, [](float x, float z) { return -0.35f * z + 0.05f * sin(x * 2); });
            t.q.m_wait = 100;
            t.q.goTo(to);
            t.go(max(18.f, 8 + 10 / k.legs.walkSpeed), stay);
            const float off = glm::distance(Heading::flat(t.q.position()), to);
            printf("  slope to %.0f %.0f: loose %.3f, slip %.3f, %.2f m off\n", to.x, to.y, t.loose, t.slip, off);
            ck("on a slope it gets there on its feet", off < 1.6f && t.loose < 0.10f && t.sunk < 0.001f && t.slip < 0.001f);
        }

        // Stands as it was modelled
        {
            Try t(k, 60, flat);
            t.q.m_wait = 100;
            t.go(2);
            float off = 0;
            for (int p = Quadruped::ThighL; p < Quadruped::PART_COUNT; ++p) off = max(off, glm::distance(t.q.joints()[p].position, k.frame.joints[p]));
            printf("  joints are %.3f m from the model\n", off);
            ck("standing, it is close to how it was modelled", off < 0.08f && t.way == 0);
        }

        // Someone comes along
        {
            Try t(k, 60, flat);
            t.q.m_wait = 100;
            t.world.threat = glm::vec3(0, 0, 0.5f * (k.habits.notices + k.habits.scares));
            t.go(1);
            ck("it watches someone who is some way off", t.q.doing() == Animal::Doing::Watching);
            t.world.threat = glm::vec3(0, 0, 0.7f * k.habits.scares);
            t.go(1);
            ck("it runs when they come close", t.q.doing() == Animal::Doing::Fleeing && t.q.speed() > 1);
            t.go(14, stay);
            const float away = glm::distance(Heading::flat(t.q.position()), Heading::flat(*t.world.threat));
            printf("  fled %.1f m at up to %.1f m/s, slip %.3f, loose %.3f, body %.1f m/s\n", away, t.fastest, t.slip, t.loose, t.jerk);
            ck("until it is safe", away > k.habits.safe && t.q.speed() == 0);
            ck("its body does not jolt", t.jerk < k.legs.runSpeed + 2.5f);
            ck("its feet keep up", t.slip < 0.001f && t.sunk < 0.001f && t.loose < 0.12f);
        }
        // Chased from all sides
        {
            Try t(k, 60, flat, 5);
            const float close = min(3.f, 0.8f * k.habits.scares);
            t.go(30, [&](Try& t) { const float a = floor(t.q.m_age) * 2.1f; t.world.threat = t.q.position() + glm::vec3(cos(a) * close, 0, sin(a) * close); });
            printf("  chased about for %.0f m, slip %.3f, loose %.3f\n", t.way, t.slip, t.loose);
            ck("chased about, it stays in one piece", t.finite && t.slip < 0.001f && t.loose < 0.25f && t.way > min(40.f, 12 * k.legs.runSpeed));
        }

        // Left alone, with the sea on one side, and then driven towards it
        {
            int moved = 0, wet = 0, wild = 0, grazed = 0;
            float loose = 0;
            for (unsigned seed = 1; seed <= 8; ++seed)
            {
                Try t(k, 30, [](float x, float) { return x * 0.12f; }, seed, -1.0f);
                t.go(100, [&](Try& t)
                {
                    wet    += t.q.position().y < -1.0f;
                    wild   += glm::length(Heading::flat(t.q.position())) > k.habits.roams + 3;
                    grazed += t.q.doing() == Animal::Doing::Grazing;
                });
                moved += t.way > 4, loose = max(loose, t.loose);
                Try d(k, 60, [](float x, float) { return x * 0.12f; }, seed, -1.5f);
                d.go(10, [&](Try& t) { t.world.threat = t.q.position() + glm::vec3(3, 0, 0); wet += t.q.position().y < -1.5f; });
            }
            printf("  %d of 8 moved, grazing %.0f%% of the time, loose %.3f, %d frames wet, %d too far\n", moved, grazed / (8 * 100 * 30.f) * 100, loose, wet, wild);
            ck("left alone, they walk about and graze", moved >= 7 && grazed > 0 && wild == 0 && loose < 0.10f);
            ck("they stay out of the sea", wet == 0);
        }
    }
    printf("%d failed\n", bad);
    return bad != 0;
}
