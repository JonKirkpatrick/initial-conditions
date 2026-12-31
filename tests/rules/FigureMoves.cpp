/**
 * @file FigureMoves.cpp
 * @brief The characters with arms and legs: how they walk, jump, roll, bounce and glide, and whether its feet, knees and hands are where they belong.
 *
 * Its argument is the folder with characters.json and models.
 */

#include "environment/CharacterControl.h"
#include "environment/CollisionWorld.cpp"
#include "environment/Figure.h"
#include "environment/Heading.h"
#include <algorithm>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>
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

/// Where the objects of a .glb are, without a window to load it with.
map<string, glm::vec3> placesIn(const string& path)
{
    ifstream file(path, ios::binary);
    uint32_t head[5]{};
    file.read(reinterpret_cast<char*>(head), sizeof head);
    string text(head[3], ' ');
    file.read(text.data(), text.size());
    map<string, glm::vec3> places;
    for (const json& node : json::parse(text).at("nodes"))
    {
        glm::vec3 at{0};
        if (node.contains("translation")) for (int i = 0; i < 3; ++i) at[i] = node["translation"][i];
        places[node.at("name")] = at;
    }
    return places;
}

const glm::vec2 EAST(1, 0), WEST(-1, 0), NORTH(0, -1);
// Of the one that is tried
float R = 0.4286f;
Figure::Frame frame;
Figure::Settings shape;
CharacterControl::Settings moves;

struct Try
{
    OrbPhysics o;
    CollisionWorld props;
    CharacterControl c;
    float slope, fps, bumps;
    unique_ptr<Figure> f;
    float capGap = 0, capDeep = 0, flattest = 1;
    vector<float> bounces; ///< How high each one got.
    float top = 0;
    float fastest = 0, highest = 0, slip = 0, sunk = 0, loose = 0, jerk = 0, worstBone = 0, airborne = 0, planted = 0;
    int frames = 0, landed = 0;
    bool finite = true;
    glm::vec3 lastFoot[2]{}, lastBody{0};
    bool wasDown[2]{}, first = true;

    Try(float fps, float degrees = 0, float bumps = 0) : slope(tan(glm::radians(degrees))), fps(fps), bumps(bumps)
    {
        OrbBody b;
        b.radius = b.groundRadius = R;
        b.inverseMass = 1 / (R * R * 3);
        b.position = {0, height(0, 0) + R + .02, 0};
        o.add(b);
        c.settings = moves;
        c.reset(EAST);
        run(1, {{}, false, false, EAST});
    }

    float height(float x, float z) const { return x * slope + bumps * sin(x * 1.7f) * cos(z * 1.3f); }
    glm::vec3 normal(float x, float z) const
    {
        const float e = .05f;
        return glm::normalize(glm::vec3(height(x - e, z) - height(x + e, z), 2 * e, height(x, z - e) - height(x, z + e)));
    }
    OrbBody& b() { return o.bodies()[0]; }
    float speed() { return glm::length(Heading::flat(b().velocity)); }

    Figure::Ball ball()
    {
        return {.centre = glm::vec3(o.drawPosition(0)), .radius = R, .velocity = b().velocity, .attitude = o.drawOrientation(0), .heading = c.heading(),
                .onGround = c.isOnGround(), .rolls = c.isRolling(), .swims = false,
                .onCap = c.isOnCap(), .glides = c.isGliding(), .pressed = c.isPressed(), .seat = nullopt};
    }

    void run(float seconds, CharacterControl::Wish w)
    {
        const float dt = 1 / fps;
        fastest = slip = sunk = loose = jerk = airborne = planted = 0;
        highest = -1e9f, frames = landed = 0;
        for (int i = 0; i < lround(seconds * fps); i++)
        {
            const glm::vec3 at(b().position);
            c.update(o, 0, w, normal(at.x, at.z), {}, dt);
            o.update(dt, [&](float x, float z) { return OrbPhysics::Ground{height(x, z), normal(x, z)}; }, props, {{0, -10000, 0}, .65f, 1.95f});
            const auto now = ball();
            if (!f) f = make_unique<Figure>(frame, shape, now);
            f->update(now, [&](float x, float z) { return height(x, z); }, dt);
            fastest = max(fastest, speed());
            highest = max(highest, now.centre.y - R - height(now.centre.x, now.centre.z));
            airborne += !now.onGround;
            top = max(top, now.centre.y - R - height(now.centre.x, now.centre.z));
            if (c.hasHopped()) bounces.push_back(0), top = 0;
            if (!bounces.empty()) bounces.back() = top;
            if (now.pressed)
            {
                // The top of the cap, which has to touch the ground
                const auto& cap = f->joints()[Figure::Cap];
                const float over = cap.position.y + (cap.rotation * glm::vec3(1, 0, 0)).y * shape.capHeight * cap.scale * cap.stretch - height(now.centre.x, now.centre.z);
                capGap = max(capGap, over), capDeep = max(capDeep, -over), flattest = min(flattest, cap.scale * cap.stretch);
            }
            landed += f->steps().size();
            frames++;
            look(dt);
        }
        airborne /= frames, planted /= frames;
    }

    void look(float dt)
    {
        const auto& j = f->joints();
        for (const auto& joint : j) finite &= isfinite(joint.position.x + joint.position.y + joint.position.z + joint.rotation.w + joint.rotation.x);
        for (int s = 0; s < 2; s++)
        {
            const auto length = [&](int a, int b) { return abs(glm::distance(j[a + s].position, j[b + s].position) - glm::distance(frame.joints[a], frame.joints[b])); };
            for (auto [a, b] : {pair(Figure::ThighR, Figure::ShinR), pair(Figure::ShinR, Figure::FootR), pair(Figure::ArmR, Figure::ForeR), pair(Figure::ForeR, Figure::HandR)})
                worstBone = max(worstBone, length(a, b));
            // The ball of the foot
            const glm::vec3 toe = j[Figure::FootR + s].position + j[Figure::FootR + s].rotation * glm::vec3(0, -.075f, -.09f);
            const float over = toe.y - height(toe.x, toe.z);
            sunk = max(sunk, -over);
            const bool down = over < .02f;
            planted += down;
            // In the middle of a step, or standing
            const float at = f->m_phase + s * .5f, phase = at - floor(at), speed = glm::length(f->m_pace);
            const float stance = min(.385f / (f->settings.stride + f->settings.strideGain * speed), .62f);
            const bool stands = f->m_moving < .02f || (phase > .28f * stance && phase < .65f * stance);
            if (stands && wasDown[s] && !first) slip = max(slip, glm::distance(Heading::flat(toe), Heading::flat(lastFoot[s])) / dt);
            wasDown[s] = stands, lastFoot[s] = toe;
        }
        const glm::vec3 body = j[Figure::Body].position - glm::vec3(o.drawPosition(0));
        if (!first) jerk = max(jerk, glm::distance(body, lastBody) / dt);
        lastBody = body, first = false;
    }
    float up() { return (f->joints()[Figure::Body].rotation * glm::vec3(0, 1, 0)).y; }
};

void bounces(float fps, const string& at)
{
    const CharacterControl::Wish still{{}, false, true, EAST}, onwards{EAST, false, true, EAST}, stop{{}, false, false, EAST};
    {
        Try t(fps);
        t.run(.05f, still);
        ck("a tap turns it over" + at, t.c.isOnCap());
        t.run(3.2f, stop);
        printf("  a tap: %zu bounce, %.1f m high, cap %.3f m off the ground and %.3f m in it, pressed to %.2f\n", t.bounces.size(), t.bounces.empty() ? 0 : t.bounces.back(), t.capGap, t.capDeep, t.flattest);
        ck("it springs up once" + at, t.bounces.size() == 1 && t.bounces[0] > 3.5f && t.bounces[0] < 5);
        ck("off its cap, which touches the ground" + at, t.capGap < .06f && t.capDeep < .06f && t.flattest < .65f);
        ck("and lands on its feet" + at, !t.c.isOnCap() && t.up() > .99f && t.speed() < .05f && t.planted > .3f);
    }
    {
        Try t(fps);
        t.run(10, still);
        printf("  held:");
        for (float high : t.bounces) printf(" %.1f", high);
        printf(" m\n");
        ck("held, it gets higher with every bounce" + at, t.bounces.size() >= 4 && t.bounces[1] > t.bounces[0] + .5f && t.bounces[2] > t.bounces[1] + .3f);
        ck("but not without end" + at, *max_element(t.bounces.begin(), t.bounces.end()) < 8.5f);
        ck("and on the spot" + at, glm::length(glm::dvec2(t.b().position.x, t.b().position.z)) < .3);
        t.run(4, stop);
        ck("until it is let go" + at, !t.c.isOnCap() && t.up() > .99f && t.speed() < .05f && t.finite && t.worstBone < .002f);
    }
    {
        Try t(fps), hill(fps, 25), cliff(fps, 65), jumped(fps);
        t.run(.5f, {EAST});
        const double from = t.b().position.x;
        t.run(4, onwards);
        hill.run(5, onwards), cliff.run(6, onwards);
        printf("  goes %.1f m in 4 s, %.1f m up a hill in 5 s, %.1f m up a cliff in 6 s\n", t.b().position.x - from, hill.b().position.x, cliff.b().position.x * cliff.slope);
        ck("it can be steered" + at, t.b().position.x - from > 12 && t.speed() < 6.5f);
        ck("it bounces up a hill" + at, hill.b().position.x > 8);
        ck("but not up a cliff" + at, cliff.b().position.x < 1.5);
        jumped.run(.3f, {{}, true, false, EAST});
        jumped.run(.05f, still);
        jumped.run(.1f, stop);
        ck("it can turn over in the middle of a jump" + at, jumped.c.isOnCap());
        jumped.run(3.5f, stop);
        ck("and springs up from there" + at, jumped.bounces.size() == 2 && jumped.bounces[1] > 3.5f && !jumped.c.isOnCap());
    }
}

void glides(float fps, const string& at)
{
    const CharacterControl::Wish still{{}, false, true, EAST}, onwards{EAST, false, true, EAST}, stop{{}, false, false, EAST};
    const auto lift = [](Try& t, float high) { t.b().position.y += high, t.b().previous = t.b().position; };
    const auto open = [](Try& t) { return t.f->joints()[Figure::WingR].scale; };
    {
        Try t(fps), falls(fps);
        ck("its wings are folded away on the ground" + at, open(t) < .01f);
        lift(t, 40), lift(falls, 40);
        falls.run(2, stop);
        t.run(2, still);
        printf("  falls at %.1f m/s, on wings at %.1f\n", -falls.b().velocity.y, -t.b().velocity.y);
        ck("wings slow its fall" + at, falls.b().velocity.y < -15 && abs(t.b().velocity.y + moves.glideFall) < .4f && t.c.isGliding() && open(t) > .95f);
        const double x = t.b().position.x, y = t.b().position.y;
        t.run(1, onwards), t.run(4, onwards);
        const double far = t.b().position.x - x, deep = y - t.b().position.y;
        printf("  glides %.1f m while it falls %.1f m, at %.1f m/s\n", far, deep, t.speed());
        ck("and carry it far" + at, far > 4 * deep && abs(t.speed() - moves.glideSpeed) < .5f);
        t.run(3, {WEST, false, true, EAST});
        ck("it can turn round" + at, t.b().velocity.x < -moves.glideSpeed * .8f);
        t.run(.6f, stop);
        ck("let go, it falls again" + at, !t.c.isGliding() && t.b().velocity.y < -5 && open(t) < .1f);
        t.run(.8f, still);
        ck("and can be caught again" + at, t.c.isGliding() && t.b().velocity.y > -moves.glideFall - .5f);
        ck("in one piece" + at, t.finite && t.worstBone < .002f);
    }
    {
        Try t(fps);
        t.run(1, onwards), t.run(3, onwards);
        printf("  leaps and glides %.1f m on the flat\n", t.b().position.x);
        ck("from the ground it takes a leap, and lands" + at, t.b().position.x > 8 && !t.c.isGliding() && t.c.isOnGround());
        const double y = t.b().position.y;
        t.run(2, still);
        ck("only once for each press" + at, abs(t.b().position.y - y) < .1 && t.highest < .1f);
        t.run(1, stop);
        ck("and stands with its wings closed" + at, t.up() > .99f && t.planted > 1 && open(t) < .01f);
    }
    {
        // A cliff keeps nobody up, and wings must not either
        Try cliff(fps, 65);
        cliff.run(6, onwards);
        ck("it does not fly up a cliff" + at, cliff.b().position.x < 2.5);
    }
}

void tryOut(const json& kind, const string& folder)
{
    string model = kind.at("model");
    printf("%s\n", model.c_str());
    transform(model.begin(), model.end(), model.begin(), ::tolower);
    const auto places = placesIn(folder + "/models/" + model + ".glb");
    const json &m = kind.at("moves"), &b = kind.at("body");
    moves = {}, shape = {}, frame = {};
    moves.walks = true, moves.springs = m.contains("springKick"), moves.glides = m.contains("glideSpeed");
    moves.hopSpeed = m.at("speed"), moves.walkGrip = m.at("grip"), moves.slowing = m.at("slowing"), moves.jumpKick = m.at("jump");
    if (moves.springs) moves.flipKick = m.at("flipKick"), moves.springKick = m.at("springKick"), moves.springMost = m.at("springMost"), moves.springGain = m.at("springGain"), moves.springTime = m.at("springTime");
    else if (moves.glides) moves.leapKick = m.at("leapKick"), moves.glideFall = m.at("glideFall"), moves.glideSpeed = m.at("glideSpeed"), moves.glideGrip = m.at("glideGrip");
    else moves.rollStart = m.at("rollStart"), moves.rollSpeed = m.at("rollSpeed"), moves.rollPush = m.at("rollPush"), moves.rollSteer = m.at("rollSteer"), moves.rollDownhill = m.at("rollDownhill");
    shape.stride = b.at("stride"), shape.strideGain = b.at("strideGain"), shape.runs = b.at("runs"), shape.lean = b.at("lean"), shape.seated = b.at("seated");
    shape.capHeight = b.value("capHeight", shape.capHeight), shape.capPressed = b.value("capPressed", shape.capPressed);
    R = moves.springs ? .381f : .4286f; // As orb_fancy.json makes them
    const int parts = Figure::PART_COUNT - (moves.glides ? 3 : moves.springs ? 8 : 7); // Hair, a cap, or wings and feelers
    int found = 0;
    for (int p = 0; p < Figure::PART_COUNT; p++)
        if (const auto at = places.find(Figure::PART_NAMES[p]); at != places.end()) frame.joints[p] = at->second, found++;
    ck("its model has every part", found == parts && places.contains("eye"));
    int simpler = 0;
    for (const char* name : Figure::PART_NAMES) simpler += places.contains(string("mid_") + name);
    ck("and a simpler version of each", simpler == parts);

    float ran[3], rolled[3];
    int n = 0;
    for (float fps : {30.f, 60.f, 144.f})
    {
        const string at = " at " + to_string(int(fps)) + " fps";
        {
            Try t(fps);
            t.run(2, {});
            printf("  standing: soles %.3f m deep, %.0f%% down, slip %.3f\n", t.sunk, t.planted * 50, t.slip);
            ck("stands on both feet" + at, t.speed() < .02f && t.planted > 1.95f && t.sunk < .012f && t.slip < .02f && t.up() > .99f);
            t.run(.3f, {EAST});
            ck("is quick to start" + at, t.speed() > 5);
            t.run(1, {EAST});
            t.run(3, {EAST});
            ran[n] = t.speed();
            printf("  runs at %.2f m/s, %d steps, %.0f%% off the ground, slip %.2f m/s, %.3f m deep, body shakes %.2f m/s\n", ran[n], t.landed, t.airborne * 100, t.slip, t.sunk, t.jerk);
            ck("runs without hopping" + at, ran[n] > 5.2f && ran[n] < 5.8f && t.highest < .03f && t.airborne == 0);
            ck("its feet stay where they are put" + at, t.slip < .5f && t.sunk < .035f);
            ck("and it takes steps" + at, t.landed > 15 && t.landed < 32);
            t.run(1, {{}});
            ck("stops" + at, t.speed() < .05f && t.planted > 1.0f);
            t.run(1, {EAST * .3f});
            t.run(2, {EAST * .3f});
            printf("  walks at %.2f m/s, slip %.2f\n", t.speed(), t.slip);
            ck("walks slowly if asked to" + at, abs(t.speed() - 1.65f) < .1f && t.slip < .6f);
            t.run(2, {WEST, false, false, EAST});
            ck("goes backwards" + at, t.b().velocity.x < -5 && t.sunk < .04f);
            t.run(1.2f, {{}, true});
            printf("  jumps %.2f m\n", t.highest);
            ck("jumps as high as ever" + at, t.highest > 1.6f && t.highest < 2.3f);
        }
        {
            Try up(fps, 25), down(fps, 25), rests(fps, 25), cliff(fps, 65), rough(fps, 0, .12f);
            up.run(3, {EAST}), down.run(3, {WEST}), rests.run(3, {}), cliff.run(3, {EAST}), rough.run(4, {EAST});
            printf("  25 degrees: %.1f m up, %.1f down; rough ground: %.0f%% in the air, %.3f m deep, %.1f m/s\n", up.b().position.x, -down.b().position.x, rough.airborne * 100, rough.sunk, rough.speed());
            ck("climbs a hill, slower than it comes down" + at, up.b().position.x > 6 && -down.b().position.x > up.b().position.x);
            ck("runs downhill without taking off" + at, down.airborne < .05f && down.sunk < .06f);
            ck("does not slide off a hill" + at, abs(rests.b().position.x) < .3 && rests.sunk < .05f);
            ck("does not climb a cliff" + at, cliff.b().position.x < 1.5);
            ck("keeps its feet on rough ground" + at, rough.airborne < .12f && rough.speed() > 4.5f);
        }
        if (moves.springs) bounces(fps, at);
        else if (moves.glides) glides(fps, at);
        else
        {
            Try level(fps), hill(fps, 15), lazy(fps, 15), aside(fps, 15);
            level.run(4, {EAST, false, true});
            hill.run(5, {WEST, false, true});
            lazy.run(5, {{}, false, true, WEST});
            aside.run(3, {{0, 1}, false, true});
            rolled[n] = hill.speed();
            printf("  rolls at %.1f m/s on the flat, %.1f after 5 s down 15 degrees, %.1f if it only lets go\n", level.speed(), hill.speed(), lazy.speed());
            ck("a roll on the flat is hardly faster than running" + at, level.speed() > 5 && level.speed() < 7.5f);
            ck("downhill it gets fast" + at, hill.speed() > 15);
            ck("all by itself" + at, lazy.speed() > 12);
            ck("and it can't roll across a hill for long" + at, aside.b().velocity.x < -4);
            hill.run(.05f, {});
            const float still = hill.speed();
            hill.run(.4f, {});
            printf("  gets up: up %.2f, %.1f m/s after %.1f\n", hill.up(), hill.speed(), still);
            ck("runs out of a roll rather than stopping dead" + at, hill.speed() > 6 && hill.speed() < still);
            hill.run(2.5f, {});
            ck("and stands up again" + at, hill.up() > .98f && hill.speed() < .1f && hill.jerk < 6);
            ck("in one piece" + at, hill.finite && hill.worstBone < .002f && level.worstBone < .002f);
        }
        n++;
    }
    ck("runs as fast at any frame rate", abs(ran[0] - ran[2]) < .2f);
    if (!moves.springs && !moves.glides) ck("rolls as fast at any frame rate", abs(rolled[0] - rolled[2]) < .08f * rolled[2]);

    // A crawl goes forwards above the water and pulls back below it
    {
        Figure::Ball ball{.centre = {0, 0, 0}, .radius = R, .velocity = {0, 0, -2.4f}, .onGround = false, .swims = true};
        Figure f(frame, shape, ball);
        const auto go = [&] { ball.centre.z -= 2.4f / 60, f.update(ball, [](float, float) { return -9.f; }, 1 / 60.f); };
        for (int i = 0; i < 90; i++) go();
        bool right = true;
        for (int s = 0; s < 2; s++)
        {
            const auto hand = [&] { return f.joints()[Figure::HandR + s].position - ball.centre; };
            float above = 0, below = 0, middle = 0;
            for (int i = 0; i < 129; i++) go(), middle += hand().y / 129; // Three strokes
            for (int i = 0; i < 129; i++)
            {
                const glm::vec3 was = hand();
                go();
                (was.y > middle ? above : below) -= hand().z - was.z;
            }
            printf("  hand %d goes %.2f m ahead above the water, and %.2f m below it\n", s, above, below);
            right = right && above > .3f && below < -.3f;
        }
        ck("its arms swim forwards", right);
    }

    // In the seats, given from the seat: the right hand, and where it points
    struct Place { const char* name; glm::vec3 grip, way; };
    for (const Place& place : {Place{"buggy", {.115f, .44f, -.50f}, {0, .55f, -.55f}}, Place{"watercraft", {.115f, .36f, -.56f}, {0, .2f, -.8f}},
                               Place{"biplane", {.030f, .40f, -.545f}, {0, .1f, -.8f}}, Place{"walker", {.33f, .44f, -.36f}, {.1f, -.35f, -.9f}}})
        for (const float tipped : {0.f, .5f})
        {
            const glm::quat turn = Heading::facing({.6f, .8f}) * glm::angleAxis(tipped, glm::vec3(0, 0, 1));
            const glm::vec3 seat(5, 3, 2);
            Figure::Ball ball{.centre = seat + turn * glm::vec3(0, R, 0), .radius = R, .attitude = turn};
            const auto left = [](glm::vec3 v) { return glm::vec3(-v.x, v.y, v.z); };
            ball.seat = Figure::Seat{seat, {seat + turn * place.grip, seat + turn * left(place.grip)}, {turn * place.way, turn * left(place.way)}, 1};
            Figure f(frame, shape, ball);
            for (int i = 0; i < 60; i++) f.update(ball, [](float, float) { return 0.f; }, 1 / 60.f);
            float away = 0, through = 0;
            // How far in front and to the side the seat reaches at each height, measured in the models of the walker and the buggy
            const auto room = [](float up) { const float h[]{0, .03f, .06f, .1f, .14f, .18f, .22f}, r[]{0, .16f, .3f, .37f, .41f, .45f, .47f};
                                             int i = 0; while (i < 5 && up > h[i + 1]) i++; return glm::mix(r[i], r[i + 1], glm::clamp((up - h[i]) / (h[i + 1] - h[i]), 0.f, 1.f)); };
            for (int s = 0; s < 2; s++)
            {
                const auto& hand = f.joints()[Figure::FistR + s];
                away = max(away, glm::distance(hand.position + hand.rotation * glm::vec3(0, -.077f, 0), ball.seat->grips[s]));
                for (const glm::vec3 sole : {glm::vec3(0, -.07f, -.204f), glm::vec3(0, -.085f, -.15f), glm::vec3(0, -.085f, 0), glm::vec3(0, -.085f, .06f)})
                {
                    const auto& foot = f.joints()[Figure::FootR + s];
                    const glm::vec3 from = glm::inverse(turn) * (foot.position + foot.rotation * sole - seat);
                    through = max(through, from.y < 0 ? 1 : glm::length(glm::vec2(from.x, from.z)) - room(from.y));
                }
            }
            printf("  %s: hands %.3f m off, feet %.3f m through the seat\n", place.name, away, through);
            ck(string("its hands reach the controls of the ") + place.name, away < .02f);
            ck("with its feet inside the seat", through < .005f);
        }
}

int main(int, char** arguments)
{
    const string folder = arguments[1];
    ifstream file(folder + "/characters.json");
    const json kinds = json::parse(file);
    ck("there is somebody with legs", !kinds.empty());
    for (const json& kind : kinds) tryOut(kind, folder);
    return bad ? 1 : 0;
}
