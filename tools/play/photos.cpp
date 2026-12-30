/**
 * @file photos.cpp
 * @brief Takes pictures of the game with a free camera and staged scenes. See tools/README.md.
 *
 * It plays a private copy of Scene_IC_Camp.cpp that play.py patches: photoCamera places the camera
 * and photoHidesHud leaves the instruments out. The scenes are in shots.inc.
 */

#include "Harness.h"
#include "environment/Biplane.h"
#include "environment/Buggy.h"
#include "environment/Walker.h"
#include "environment/Watercraft.h"
#include "environment/Bridge.h"
#include <functional>
#include <cstring>
#include <fstream>
const sf::Vector2u testWindow = std::string(getenv("SIZE") ? getenv("SIZE") : "") == "4K" ? sf::Vector2u{3840, 2160} : getenv("SIZE") ? sf::Vector2u{2560, 1440} : sf::Vector2u{1280, 720};
bool photoHidesHud = true; ///< Leaves out the instruments.
std::function<void()> photoCamera; ///< Places the camera each frame, unless it is empty.
using glm::vec2;
using glm::vec3;

int main(int n, char** a)
{
    TestGame g;
    auto c = g.camp;
    auto& E = c->m_entityManager;
    auto& P = c->m_orbs->m_orbPhysics;
    auto& in = E.getInput(c->m_player);
    auto& me = E.getTransform(c->m_player);
    c->m_weather.changesByItself = false;
    if (c->m_played->m_playsCharacter) c->leaveCharacter();
    const float sea = c->m_seaLevel;
    const float DAYLAT = c->m_latitude, DAYLON = c->m_longitude;
    auto H = [&](float x, float z) {
        return c->heightAt(x, z);
    };
    auto when = [&](int y, int m, int d, double h) {
        c->m_gameYear = y;
        c->m_gameMonth = m;
        c->m_gameDayOfMonth = d;
        c->m_gameTimeOfDay = h;
        c->updateAstronomySystem();
        c->updateShadowSun();
    };
    auto air = [&](float wind, float cover, float dir = 200) {
        c->m_windSpeed = wind;
        c->m_cloudCover = cover;
        c->m_windDirection = {std::sin(glm::radians(dir)), -std::cos(glm::radians(dir))};
    };
    auto sunWay = [&] {
        auto s = c->m_astroState.sunDirection;
        return glm::normalize(vec2(s.x, s.z));
    };
    auto moonWay = [&] {
        auto s = c->m_astroState.moonDirection;
        return glm::normalize(vec2(s.x, s.z));
    };
    auto turn = [](vec2 v, float deg) {
        float r = glm::radians(deg);
        return vec2(v.x * std::cos(r) - v.y * std::sin(r), v.x * std::sin(r) + v.y * std::cos(r));
    };
    auto cam = [&](std::function<std::pair<vec3, vec3>()> f, float fov = 45, float roll = 0) {
        photoCamera = [=, &E] {
            auto [eye, at] = f();
            auto& t = E.getTransform(c->m_camera);
            t.pos = {eye.x, eye.y, eye.z};
            auto q = glm::quatLookAt(glm::normalize(at - eye), vec3(0, 1, 0)) * glm::angleAxis(glm::radians(roll), vec3(0, 0, 1));
            t.setOrientation(q);
            auto& v = E.getCamera(c->m_camera);
            v.fovY = glm::radians(fov);
            v.nearPlane = .15f;
        };
    };
    auto still = [&](vec3 eye, vec3 at, float fov = 45, float roll = 0) {
        cam([=] { return std::pair(eye, at); }, fov, roll);
    };
    auto onGround = [&](vec2 p, float up) {
        return vec3(p.x, std::max(H(p.x, p.y), sea) + up, p.y);
    };
    auto go = [&](float x, float z) {
        if (c->m_played->m_playsCharacter) c->leaveCharacter();
        c->m_ride->m_riding = Ride::Riding::No;
        photoCamera = nullptr;
        in = CInput();
        photoHidesHud = true;
        me.pos = {x, std::max(H(x, z), sea) + 2, z};
        me.velocity = {};
        g.wait(1.6f);
        me.pos = {x, std::max(H(x, z), sea - 1) + .1f, z};
        g.wait(getenv("SIZE") ? 1.6f : .8f);
    };
    // One like the Eric Harvie Bridge, over the harbour. The game itself has none at the moment
    auto bridge = [&]() -> const Bridge& {
        if (c->m_land->m_bridges.empty()) c->m_placedProps->addBridge({{11693.6f, 8062.8f}, {11612.3f, 8029.1f}, 3.2f});
        return c->m_land->m_bridges.at(0);
    };
    auto self = [&]() -> OrbBody& {
        return P.bodies()[E.getOrb(c->m_played->m_character).body];
    };
    auto become = [&](int kind, vec2 p, vec2 facing, float up = 0) {
        c->becomeCharacter(kind);
        g.run(2);
        auto& b = self();
        float y = std::max(c->floorAt(p.x, 1e4f, p.y), sea - .3f);
        b.position = b.previous = glm::dvec3(p.x, y + b.groundRadius + .02 + up, p.y);
        b.velocity = {};
        c->m_played->m_characterControl.reset(glm::normalize(facing));
        g.wait(.7f);
    };
    auto here = [&] {
        auto p = E.getTransform(c->m_played->m_character).pos;
        return vec3(p.x, p.y, p.z);
    };
    auto fancy = [&](int kind, vec2 p, float r, vec2 facing, EyeMood mood = EyeMood::Happy) {
        const float hover = Assets::Instance().getOrbFancyHover(kind) * r;
        CTransform3D t(sf::Vector3f(p.x, H(p.x, p.y) + r + hover, p.y));
        t.setOrientation(Heading::facing(glm::normalize(facing)));
        CEyes e;
        e.mood = mood;
        c->m_entityManager.queueSpawn("orbFancy", [=](SoAEntityHandle o, EntityManager& em) { em.addTransform(o, t); em.addOrb(o, COrb(r)); em.addBob(o, CBob(.3f, .03f, 0)); em.addEyes(o, e); em.getOrb(o).speciesIdx = kind; em.getOrb(o).hover = hover; });
    };
    auto animal = [&](int species, vec2 p, float r, vec2 facing, EyeMood mood = EyeMood::Calm) {
        CTransform3D t(sf::Vector3f(p.x, c->floorAt(p.x, 1e4f, p.y) + r, p.y));
        t.setOrientation(Heading::facing(glm::normalize(facing)));
        CEyes e;
        e.mood = mood;
        e.feeling = mood;
        e.feelingTime = 30;
        e.moodTime = 30;
        c->m_entityManager.queueSpawn("orb", [=](SoAEntityHandle o, EntityManager& em) { em.addTransform(o, t); em.addOrb(o, COrb(r)); em.addBob(o, CBob(.3f, .03f, 0)); em.addEyes(o, e); em.getOrb(o).speciesIdx = species; });
    };
    // Everyone near a place looks at a point and faces it
    auto pose = [&](vec2 near, float within, std::function<vec3()> target, EyeMood mood) {
        for (const char* tag : {"orb", "orbFancy"}) for (auto e : E.getEntities(tag)) {
            auto p = E.getTransform(e).pos;
            if (glm::distance(vec2(p.x, p.z), near) > within) continue;
            auto& y = E.getEyes(e);
            y.feeling = mood;
            y.feelingTime = 9;
            y.feelingFrom = target();
            y.lookTarget = target();
            y.nextBlink = 5;
            y.blinkTime = 0;
            int i = E.getOrb(e).body;
            if (i >= 0) {
                auto t = target();
                P.holdAttitude(i, Heading::facing(glm::normalize(vec2(t.x, t.z) - vec2(p.x, p.z))), true);
            }
        }
    };
    auto clearOrbs = [&](vec2 at, float r) {
        for (const char* tag : {"orb", "orbFancy"}) for (auto e : E.getEntities(tag)) {
            auto p = E.getTransform(e).pos;
            if (glm::distance(vec2(p.x, p.z), at) < r && !(c->m_played->m_playsCharacter && e == c->m_played->m_character)) c->m_entityManager.destroyEntity(e);
        }
        g.run(3);
    };
    auto ride = [&](const char* kind, vec2 p, vec2 heading, int who) -> Vehicle& {
        if (!c->m_vehicles->addVehicle(kind, p, heading)) {
            bool ok = c->m_vehicles->addVehicle(kind, {11896, 8325}, heading);
            printf("no room for %s, elsewhere %d\n", kind, ok);
        }
        c->becomeCharacter(who);
        int b = E.getOrb(c->m_played->m_character).body;
        if (b >= 0) c->m_orbs->removeOrbBody(b);
        c->m_ride->m_ridden = int(c->m_vehicles->m_vehicles.size()) - 1;
        c->m_ride->m_riding = Ride::Riding::Seated;
        c->m_ride->m_lookingTo = heading;
        c->m_ride->m_lookingUp = 0;
        c->m_vehicles->m_vehicles.back().isSolid = false;
        return *c->m_vehicles->m_vehicles.back().vehicle;
    };
    auto chase = [&](Vehicle& v, float ahead, float aside, float up, float aim = .8f, float fov = 45, float roll = 0) {
        Vehicle* p = &v;
        cam([=] { vec2 h = p->heading(), s(-h.y, h.x); vec3 at = p->position(); vec3 eye = at + vec3(h.x * ahead + s.x * aside, up, h.y * ahead + s.y * aside); eye.y = std::max(eye.y, H(eye.x, eye.z) + .3f); return std::pair(eye, at + vec3(0, aim, 0)); }, fov, roll);
    };
    auto rock = [&](vec2 near, float within, float least, float most, float flat = .97f) {
        vec3 best(0);
        float d = 1e9f;
        for (auto& [k, cell] : c->m_wildPlants->m_rocks) for (auto& r : cell.plants) {
            auto q = r.instance.positionAndScale;
            float h = c->m_wildPlants->m_kinds[r.kind].model->model().height() * q.w, e = glm::distance(vec2(q.x, q.z), near);
            if (h >= least && h <= most && e < within && e < d && c->normalAt(q.x, q.z).y > flat) d = e, best = vec3(q);
        }
        return best;
    };
    auto tree = [&](const char* name, vec2 near, float within) {
        auto* m = Assets::Instance().getModel(name);
        vec3 best(0);
        float most = 0;
        for (auto& [k, cell] : c->m_wildPlants->m_trees) for (auto& r : cell.plants) {
            auto q = r.instance.positionAndScale;
            if (&c->m_wildPlants->m_kinds[r.kind].model->model() == m && glm::distance(vec2(q.x, q.z), near) < within && q.w > most) most = q.w, best = vec3(q);
        }
        return best;
    };
    auto plant = [&](const char* name, vec2 near, float within, int least) {
        auto* m = Assets::Instance().getModel(name);
        std::vector<vec3> all;
        for (auto& [k, cell] : c->m_wildPlants->m_plants) for (auto& r : cell.plants) {
            auto q = r.instance.positionAndScale;
            if (&c->m_wildPlants->m_kinds[r.kind].model->model() == m && glm::distance(vec2(q.x, q.z), near) < within) all.push_back(vec3(q));
        }
        vec3 best = all.empty() ? vec3(near.x, H(near.x, near.y), near.y) : all[0];
        int top = -1;
        for (auto& p : all) {
            int k = 0;
            for (auto& q : all) k += glm::distance(p, q) < 5;
            if (k > top) top = k, best = p;
        }
        (void)least;
        return best;
    };
    vec2 barrens(0);
    { int most = -1; for (auto& [k, cell] : c->m_wildPlants->m_rocks) for (auto& r : cell.plants) { auto q = r.instance.positionAndScale; vec2 p(q.x, q.z); if (glm::distance(p, vec2(11000, 8900)) > 1500 || c->m_wildPlants->m_growth->woodsAt(p) > .35f) continue; int k2 = 0; for (auto& [k3, c2] : c->m_wildPlants->m_rocks) for (auto& s : c2.plants) k2 += glm::distance(vec2(s.instance.positionAndScale.x, s.instance.positionAndScale.z), p) < 30; if (k2 > most) most = k2, barrens = p; } } printf("barrens %.0f %.0f lat %.2f lon %.2f\n", barrens.x, barrens.y, DAYLAT, DAYLON);
    // Lit from the side the camera is on
    auto lit = [&](vec3 at, float dist, float off, float up, float aim, float fov = 45) {
        vec2 w = turn(sunWay(), off);
        vec3 e = onGround(vec2(at.x, at.z) + w * dist, up);
        still(e, at + vec3(0, aim, 0), fov);
        return e;
    };
    auto fly = [&](vec2 p, float h, vec2 way, int who) -> Biplane& {
        auto& v = static_cast<Biplane&>(ride("Biplane", {11896, 8325}, way, who));
        v = Biplane(v.m_frame, {p.x, 0, p.y}, way, Vehicle::World{.height = [&](float x, float z) { return H(x, z); }, .normal = [](float, float) { return vec3(0, 1, 0); }});
        v.m_centre.y = std::max(H(p.x, p.y), sea) + h;
        v.m_velocity = vec3(way.x, 0, way.y) * 20.f;
        c->m_vehicles->m_vehicles.back().isSolid = false;
        c->m_ride->m_lookingTo = way;
        in.forward = true;
        return v;
    };
    auto take = [&](const char* name, float settle = .6f) {
        g.wait(settle);
        g.snap(name);
        g.run(2);
        printf("took %s\n", name);
        fflush(stdout);
    };
    std::vector<std::pair<std::string, std::function<void()>>> shots;
#include "shots.inc"
    for (auto& [name, f] : shots) {
        bool wanted = n < 2;
        for (int i = 1; i < n; i++) wanted |= name.starts_with(a[i]);
        if (!wanted) continue;
        c->m_latitude = DAYLAT, c->m_longitude = DAYLON;
        f();
    }
    printf("GL errors %d\n", glErrs);
}
