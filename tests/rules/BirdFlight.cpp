/**
 * @file BirdFlight.cpp
 * @brief How cranes, eagles, geese and the other birds walk, take off, fly and land, with the real models and settings.
 *
 * Its argument is the folder with animals.json and models.
 */

#include "environment/Bird.h"
#include "environment/Heading.h"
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
Bird::Frame frameOf(const string& path, int& found)
{
    ifstream file(path, ios::binary);
    uint32_t head[5]{};
    file.read(reinterpret_cast<char*>(head), sizeof head);
    string text(head[3], ' ');
    file.read(text.data(), text.size());
    Bird::Frame f;
    found = 0;
    for (const json& node : json::parse(text).at("nodes"))
    {
        glm::vec3 at{0};
        if (node.contains("translation")) for (int i = 0; i < 3; ++i) at[i] = node["translation"][i];
        const string name = node.at("name");
        for (int p = 0; p < Bird::PART_COUNT; ++p)
            if (name == Bird::PART_NAMES[p]) f.joints[p] = at, ++found;
        if (name == "eye") f.eye = at, ++found;
        if (name == "toe") f.toe = at, ++found;
    }
    return f;
}

struct Kind { string name; Bird::Frame frame; Bird::Settings set; Animal::Habits habits; };

struct Try
{
    float fps;
    Animal::World world;
    Bird b;
    float slip = 0, sunk = 0, loose = 0, highest = 0, fastest = 0, way = 0;
    float jump = 0, turn = 0; ///< Most a part moves against the body in a second, and turns
    float under = 0;          ///< Deepest it is below the ground
    int landings = 0, starts = 0;
    bool finite = true, first = true;
    array<Animal::Joint, Bird::PART_COUNT> last;
    glm::vec3 lastAt{0};

    Try(const Kind& k, float fps, function<float(float, float)> land, unsigned seed = 1, float sea = -1e9f)
        : fps(fps), world{.height = land, .seaLevel = sea}, b(k.frame, k.set, k.habits, {0, 0}, {0, -1}, seed, world) { b.m_stays = 1e9f; }

    /// Lowest point of a foot as it is drawn.
    glm::vec3 sole(int leg) const
    {
        const auto& j = b.joints()[Bird::ToesL + leg];
        glm::vec3 tip = b.m_frame.toe - b.m_frame.joints[Bird::ToesR];
        return j.position + j.rotation * tip;
    }

    void go(float seconds, function<void(Try&)> each = {})
    {
        for (int i = 0; i < int(seconds * fps); ++i)
        {
            const auto before = b.m_legs;
            const auto was = b.flight();
            const bool walked = was == Bird::Flight::Grounded;
            const glm::vec3 from = b.position();
            b.update(world, 1 / fps);
            if (each) each(*this);
            const auto now = b.flight();
            const bool walks = now == Bird::Flight::Grounded;
            landings += walks && !walked;
            starts += walked && !walks;
            way += glm::distance(from, b.position());
            fastest = max(fastest, glm::distance(from, b.position()) * fps);
            const float floor = world.height(b.position().x, b.position().z);
            highest = max(highest, b.position().y - floor);
            under = max(under, floor - b.position().y);
            if (walks && walked)
                for (int l = 0; l < 2; ++l)
                {
                    const auto& leg = b.m_legs[l];
                    if (before[l].isDown && leg.isDown) slip = max(slip, glm::distance(before[l].place, leg.place));
                    sunk = max(sunk, world.height(leg.place.x, leg.place.z) - leg.place.y);
                    if (leg.isDown && leg.slope > -0.05f) loose = max(loose, glm::distance(sole(l), leg.place));
                }
            for (int p = 0; p < Bird::PART_COUNT; ++p)
            {
                const auto& j = b.joints()[p];
                finite &= isfinite(j.position.x + j.position.y + j.position.z + j.rotation.x + j.rotation.w) && abs(glm::length(j.rotation) - 1) < 1e-3f
                       && j.scale > 0.3f && j.scale <= 1.001f;
                if (first) continue;
                const float moved = glm::length((j.position - b.position()) - (last[p].position - lastAt)) * fps;
                const float turned = 2 * acos(min(abs(glm::dot(j.rotation, last[p].rotation)), 1.f)) * fps;
                if (moved > jump) jump = moved, jumper = p;
                if (turned > turn) turn = turned, turner = p;
                if (p >= Bird::ShinL && turned > legTurn) legTurn = turned;
            }
            copy(b.joints().begin(), b.joints().end(), last.begin());
            lastAt = b.position();
            first = false;
        }
    }
    int jumper = 0, turner = 0;
    float legTurn = 0; ///< The same for the legs alone
};

float flat(float, float) { return 0; }
void stay(Try& t) { if (t.b.doing() != Animal::Doing::Going) t.b.m_wait = 100; }

int main(int argc, char** argv)
{
    const string bin = argc > 1 ? argv[1] : "bin";
    vector<Kind> kinds;
    for (const json& e : json::parse(ifstream(bin + "/animals.json")))
    {
        if (e.value("moves", "") != "flies") continue;
        Kind k;
        k.name = e.at("name");
        string file = k.name;
        file[0] = tolower(file[0]);
        int found = 0;
        k.frame = frameOf(bin + "/models/" + file + ".glb", found);
        ck(k.name + " has every part", found == Bird::PART_COUNT + 2);
        const json &l = e.at("legs"), &f = e.at("flight"), &h = e.at("habits");
        auto& s = k.set;
        s.walkSpeed = l.at("walkSpeed"), s.walkTime = l.at("walkTime"), s.turnSpeed = l.at("turnSpeed"), s.upright = l.at("upright");
        s.neckUp = l.at("neckUp"), s.bows = l.at("bows"), s.headDown = l.at("headDown"), s.bobs = l.at("bobs"), s.waddles = l.at("waddles");
        s.radius = l.at("radius"), s.height = l.at("height");
        s.flySpeed = f.at("speed"), s.climbs = f.at("climbs"), s.cruises = f.at("cruises"), s.flapTime = f.at("flapTime"), s.flaps = f.at("flaps");
        s.glides = f.at("glides"), s.stays = f.at("stays"), s.soars = f.at("soars"), s.circles = f.value("circles", s.circles);
        s.folded = f.at("folded"), s.drops = f.at("drops"), s.tucks = f.at("tucks");
        auto& b = k.habits;
        b.notices = h.at("notices"), b.scares = h.at("scares"), b.safe = h.at("safe"), b.roams = h.at("roams");
        b.nearest = h.at("nearest"), b.furthest = h.at("furthest"), b.grazes = h.at("grazes");
        kinds.push_back(k);
    }
    ck("there are six of them", kinds.size() == 6);

    for (const Kind& k : kinds)
    {
        printf("--- %s\n", k.name.c_str());
        for (float fps : {20.f, 60.f, 144.f})
        {
            Try t(k, fps, flat);
            t.b.m_wait = 100;
            t.b.goTo({2, -6});
            t.go(20, stay);
            const float off = glm::distance(Heading::flat(t.b.position()), glm::vec2(2, -6));
            printf("  %.0f fps: ended %.2f m off, slip %.3f, loose %.3f, parts %.1f m/s (%s)\n", fps, off, t.slip, t.loose, t.jump, Bird::PART_NAMES[t.jumper]);
            ck("it walks there and stands", off < 1.0f && t.b.speed() == 0 && t.highest == 0);
            ck("  its feet do not slip or sink", t.slip < 0.001f && t.sunk < 0.001f);
            ck("  its legs reach its feet", t.finite && t.loose < 0.03f);
        }
        {
            Try t(k, 60, [](float x, float z) { return -0.3f * z + 0.05f * sin(x * 2); });
            t.b.m_wait = 100;
            t.b.goTo({3, -6});
            t.go(20, stay);
            printf("  uphill: loose %.3f, slip %.3f\n", t.loose, t.slip);
            ck("on a slope it stays on its feet", t.loose < 0.05f && t.slip < 0.001f && t.sunk < 0.001f && t.way > 5);
        }
        // How it stands and eats
        {
            Try t(k, 60, flat);
            t.b.m_wait = 100;
            t.go(2);
            float low = 1e9f, tall = 0;
            for (int p = 0; p < Bird::PART_COUNT; ++p)
                if (p != Bird::ToesL && p != Bird::ToesR) low = min(low, t.b.joints()[p].position.y);
            tall = t.b.head().position.y;
            // The fans, from the wrist back
            const auto& fan = t.b.joints()[Bird::FanCR];
            const glm::vec3 tip = fan.position + fan.rotation * glm::vec3((k.set.height > 0.8f ? 0.6f : 0.25f) * fan.scale, 0, 0);
            printf("  stands with its head at %.2f m, wing tips %.2f m up and %.2f to the side\n", tall, tip.y, tip.x);
            ck("standing, its head is up and its wings are closed", tall > 0.7f * k.set.height && tip.y > 0.02f && abs(tip.x) < 0.25f && low > 0.02f);
            t.b.m_doing = Animal::Doing::Grazing;
            t.go(3, [](Try& t) { t.b.m_wait = 100; });
            printf("  grazes with its head at %.2f m\n", t.b.head().position.y);
            ck("it can reach the ground", t.b.head().position.y < 0.45f * tall);
        }
        // Someone comes along
        for (float fps : {20.f, 60.f, 144.f})
        {
            Try t(k, fps, flat, 3);
            t.b.m_wait = 100;
            t.world.threat = glm::vec3(0, 0, 0.5f * (k.habits.notices + k.habits.scares));
            t.go(1);
            ck("it watches someone who is some way off", t.b.doing() == Animal::Doing::Watching && t.starts == 0);
            t.world.threat = glm::vec3(0, 0, 0.8f * k.habits.scares);
            t.go(1.5f);
            ck("it flies when they come close", t.b.isAirborne() && t.b.doing() == Animal::Doing::Fleeing && t.b.position().y > 1);
            t.jump = 0, t.turn = 0, t.legTurn = 0;
            t.go(60, [](Try& t) { t.b.m_stays = 1e9f; stay(t); });
            const float away = glm::distance(Heading::flat(t.b.position()), Heading::flat(*t.world.threat));
            printf("  %.0f fps: fled %.0f m, %.1f m high, at up to %.1f m/s; parts %.1f m/s (%s) %.0f rad/s (%s)\n", fps, away, t.highest, t.fastest,
                   t.jump, Bird::PART_NAMES[t.jumper], t.turn, Bird::PART_NAMES[t.turner]);
            ck("and lands where it is safe, once", away > k.habits.safe && t.landings == 1 && t.starts <= 1 && t.b.flight() == Bird::Flight::Grounded);
            ck("  high enough, and never into the ground", t.highest > min(5.f, 0.6f * k.set.cruises) && t.under < 0.001f);
            const float quickest = max(30.f, 2.2f * k.set.flaps * 6.28f / k.set.flapTime); // Small wings beat fast
            ck("  nothing jumps", t.finite && t.jump < 14 && t.turn < quickest && t.legTurn < 30 && t.fastest < 1.4f * k.set.flySpeed);
        }
        // Of its own accord, over hills beside the sea, with someone chasing it now and then
        {
            int landed = 0, wet = 0, stuck = 0, deep = 0;
            float far = 0, air = 0, all = 0, highest = 0;
            for (unsigned seed = 1; seed <= 8; ++seed)
            {
                Try t(k, 30, [](float x, float z) { return 6 + x * 0.15f + 3 * sin(z * 0.05f); }, seed, 0);
                t.b.m_stays = 5;
                float up = 0;
                t.go(240, [&](Try& t)
                {
                    t.b.m_stays = min(t.b.m_stays, 15.f);
                    const auto at = t.b.position();
                    if (t.b.flight() == Bird::Flight::Grounded) wet += at.y < 0, up = 0;
                    else up += 1 / 30.f;
                    wet += at.y < 0;
                    stuck += up > 170;
                    air += t.b.isAirborne(), ++all;
                    far = max(far, glm::length(Heading::flat(at)));
                });
                deep += t.under > 0.001f || !t.finite;
                landed += t.landings;
                highest = max(highest, t.highest);
            }
            printf("  %d landings, %.0f%% in the air, up to %.0f m from home and %.0f m high; %d wet, %d stuck, %d in the ground\n", landed, 100 * air / all, far, highest, wet, stuck, deep);
            ck("it flies about by itself and lands again", landed >= 12 && stuck == 0);
            ck("on dry land, around its home", wet == 0 && deep == 0 && far < k.habits.roams + 2.5f * k.set.circles + 60);
        }
        {
            Try t(k, 60, [](float x, float) { return x * 0.1f; }, 7, -1);
            t.go(90, [&](Try& t)
            {
                if (t.b.flight() == Bird::Flight::Grounded) t.world.threat = t.b.position() + glm::vec3(min(4.f, 0.8f * k.habits.scares), 0, 0);
            });
            printf("  chased towards the sea: %d starts, %d landings, slip %.3f\n", t.starts, t.landings, t.slip);
            ck("chased towards the sea, it always finds land", t.finite && t.starts >= 3 && t.landings >= 2 && t.under < 0.001f);
        }
        // Cruising, a crane's legs are straight behind it and an eagle's are out of sight below its tail
        {
            Try t(k, 60, flat, 4);
            t.b.takeOff();
            t.b.m_soars = 1000;
            t.go(12);
            const auto J = [&](int p) { return t.b.joints()[p].position; };
            const glm::vec2 h = t.b.heading();
            const float length = glm::distance(k.frame.joints[Bird::ShinR], k.frame.joints[Bird::ToesR]);
            const glm::vec3 leg = J(Bird::ToesR) - J(Bird::ShinR);
            const float stretched = glm::length(leg) / length, behind = -glm::dot(Heading::flat(leg), h) / length;
            printf("  cruising, legs stretched %.2f, feet %.2f of their length behind\n", stretched, behind);
            ck("in flight its legs are out of the way", k.set.tucks ? stretched < 0.85f && behind > 0.1f : stretched > 0.97f && behind > 0.85f);
        }
        // Blocked places
        {
            Try t(k, 60, flat, 9);
            t.world.isClear = [](const glm::vec3& p) { return p.x > 0; };
            t.b.takeOff();
            t.go(200);
            ck("it only lands where there is room", t.landings >= 1 && (t.b.flight() != Bird::Flight::Grounded || t.b.position().x > -3));
        }
    }
    printf("%d failed\n", bad);
    return bad != 0;
}
