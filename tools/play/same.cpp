/**
 * @file same.cpp
 * @brief Plays the same frames every time, to show whether a change to the code changed the game.
 *
 * It takes a little of everything: walking, swimming, diving, a gate, a character, the four vehicles,
 * day and night. play.py runs its parts side by side: foot, orbs, land, sea and sky. Pictures and
 * files of numbers go to a folder, which tools/compare.py compares with another one. It plays a private copy of Scene_IC_Camp.cpp that
 * play.py patches: each frame takes 1/60 s, and sameSettle() waits for whatever other threads do.
 */

#include "Harness.h"
#include "environment/Watercraft.h"
#include <cstdarg>
#include <filesystem>
#include <thread>

const sf::Vector2u testWindow{1280, 720};
sf::Vector2i       sameMouse{700, 450}; ///< Where the scene finds the mouse.

using glm::vec2;
using glm::vec3;

/** @brief Called at the end of every update. Whatever is on its way arrives in the next frame. */
void sameSettle(Scene_IC_Camp& camp)
{
    static Scene_IC_Camp* known = nullptr;
    static WorldCoordinates::Square::TileCoord centre;

    if (camp.m_waterSurface->m_shore.m_next.valid()) camp.m_waterSurface->m_shore.m_next.wait();

    auto& land = *camp.m_terrainStreamer;
    if (known != &camp) camp.m_weather = Weather(5), camp.m_weather.changesByItself = false; // It had a random seed
    if (known != &camp) camp.m_overlay->m_drawHexGrid = true; // Older builds always drew it, and pictures are compared with theirs
    if (known == &camp && land.m_centerTileCoord != centre)
    {
        const size_t expected = std::count(land.m_slotValid.begin(), land.m_slotValid.end(), false);
        for (int tries = 0;; ++tries)
        {
            {
                std::lock_guard<std::mutex> lock(land.m_completionQueueMutex);
                if (land.m_completionQueue.size() >= expected) break;
            }
            if (tries > 20000)
            {
                printf("The land did not load\n");
                exit(1);
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    }
    known  = &camp;
    centre = land.m_centerTileCoord;
}

int main(int count, char** arguments)
{
    if (count != 3) return 1;
    const std::string folder = arguments[1], part = arguments[2];
    FILE* numbers = fopen(("../pictures/" + folder + "/numbers_" + part + ".txt").c_str(), "w");

    TestGame g;
    glDisable(GL_MULTISAMPLE); // With it, the graphics card draws the sea a little differently each time, even the same frame
    auto  c  = g.camp;
    auto& E  = c->m_entityManager;
    auto& P  = c->m_orbs->m_orbPhysics;
    auto& in = E.getInput(c->m_player);
    auto& me = E.getTransform(c->m_player);
    using Riding = Ride::Riding;
    const float sea = c->m_seaLevel;

    // ---- Numbers ----
    int frame = 0;
    const auto write = [&](const char* name, const sf::Vector3f& p, const sf::Vector3f& v, glm::quat q)
    {
        fprintf(numbers, "%d %s at %.9g %.9g %.9g going %.9g %.9g %.9g facing %.9g %.9g %.9g %.9g\n", frame, name, p.x, p.y, p.z, v.x, v.y, v.z, q.w, q.x, q.y, q.z);
    };
    const auto writeThem = [&](bool all)
    {
        write("player", me.pos, me.velocity, me.orientation());
        const auto& camera = E.getTransform(c->m_camera);
        write("camera", camera.pos, camera.velocity, camera.orientation());
        if (c->m_played->m_playsCharacter) write("character", E.getTransform(c->m_played->m_character).pos, E.getTransform(c->m_played->m_character).velocity, E.getTransform(c->m_played->m_character).orientation());
        for (auto& v : c->m_vehicles->m_vehicles)
        {
            const vec3 p = v.vehicle->position(), s = v.vehicle->velocity();
            write("vehicle", {p.x, p.y, p.z}, {s.x, s.y, s.z}, v.vehicle->body().rotation);
        }
        unsigned long long sum = 1469598103934665603ull;
        for (auto& b : P.bodies())
        {
            const auto& orb = E.getOrb(b.owner);
            const auto& eyes = E.getEyes(b.owner);
            const double values[] = {b.position.x, b.position.y, b.position.z, b.velocity.x, b.velocity.y, b.velocity.z, b.spin.x, b.spin.y, b.spin.z,
                                     double(orb.trip.mood), double(eyes.mood), eyes.gazeDirection.x, eyes.gazeDirection.y, eyes.eyelidClosure, eyes.pupilDilation};
            for (const unsigned char* byte = (const unsigned char*)values; byte < (const unsigned char*)(values + std::size(values)); ++byte) sum = (sum ^ *byte) * 1099511628211ull;
            if (!all) continue;
            fprintf(numbers, "%d orb %u", frame, unsigned(b.owner.index));
            for (double value : values) fprintf(numbers, " %.9g", value);
            fprintf(numbers, "\n");
        }
        fprintf(numbers, "%d %zu orbs %016llx, wind %.9g %.9g %.9g clouds %.9g hour %.12g diving %.9g riding %d\n", frame, P.bodies().size(), sum,
                c->m_windDirection.x, c->m_windDirection.y, c->m_windSpeed, c->m_cloudCover, double(c->m_gameTimeOfDay), c->m_onFoot->m_diveFactor, int(c->m_ride->m_riding));
        for (auto& gate : c->m_gates->m_gates) fprintf(numbers, "%d gate %.9g\n", frame, gate.angle);
    };
    const auto play = [&](float seconds)
    {
        for (int i = std::lround(seconds * 60); i > 0; --i)
        {
            g.run(1);
            if (++frame % 10 == 0) writeThem(false);
        }
    };
    const auto snap = [&](const std::string& name)
    {
        g.snap(folder + "/" + name), ++frame;
        fprintf(numbers, "%d picture %s\n", frame, name.c_str());
        writeThem(true);
        fflush(numbers);
        const vec3 at(me.pos.x, me.pos.y, me.pos.z);
        printf("%-22s at %.0f %.1f %.0f, %zu orbs, riding %d\n", name.c_str(), at.x, at.y, at.z, P.bodies().size(), int(c->m_ride->m_riding));
        fflush(stdout);
    };

    // ---- Staging ----
    const auto when = [&](int year, int month, int day, double hour)
    {
        c->m_gameYear = year, c->m_gameMonth = month, c->m_gameDayOfMonth = day, c->m_gameTimeOfDay = hour;
        c->updateAstronomySystem();
        c->updateShadowSun();
    };
    const auto air = [&](vec2 direction, float speed, float clouds)
    {
        c->m_windDirection = {direction.x, direction.y}, c->m_windSpeed = speed, c->m_cloudCover = clouds;
    };
    const auto look = [&](vec2 way, float up) { me.setOrientation(Heading::facing(glm::normalize(way)) * glm::angleAxis(up, vec3(1, 0, 0))); };
    const auto go = [&](vec2 place, vec2 way, float up = 0)
    {
        in = CInput();
        if (c->m_played->m_playsCharacter) c->leaveCharacter();
        c->m_ride->m_riding = Riding::No;
        me.velocity = {};
        me.pos = {place.x, std::max(c->heightAt(place.x, place.y), sea) + 2, place.y};
        play(.2f); // The land loads
        me.velocity = {};
        me.pos.y = std::max(c->heightAt(place.x, place.y), sea - 1) + .1f;
        look(way, up);
        play(.8f);
    };
    const auto mouse = [&](float x, float y, float seconds)
    {
        for (int i = std::lround(seconds * 60); i > 0; --i) in.mouseDelta = {x, y}, play(1 / 60.f);
        in.mouseDelta = {0, 0};
    };
    const auto press = [&](std::string_view action)
    {
        g.act(action);
        g.currentScene()->doAction(Action(std::string(action), "END"));
    };
    const auto find = [&](vec2 from, auto&& suits)
    {
        for (int i = 0; i < 40000; ++i)
        {
            const float r = 2.f * std::sqrt(float(i)), a = i * 2.39996f;
            const vec2 p = from + r * vec2(std::cos(a), std::sin(a));
            if (suits(p)) return p;
        }
        printf("Found no such place\n");
        exit(1);
    };
    const auto depth = [&](vec2 p) { return sea - c->heightAt(p.x, p.y); };
    const auto toDeep = [&](vec2 p) // The way to the most open water
    {
        vec2 best(1, 0);
        float most = -1e9f;
        for (int i = 0; i < 32; ++i)
        {
            const vec2 way(std::cos(i * .19635f), std::sin(i * .19635f));
            float sum = 0;
            for (int m = 10; m <= 200; m += 10) sum += std::clamp(depth(p + way * float(m)), -20.f, 4.5f);
            if (sum > most) most = sum, best = way;
        }
        return best;
    };

    const vec2 start(11874, 8309), field(10422, 9701), woods(9450, 9300);
    const vec2 shore = find({11530, 8700}, [&](vec2 p) { return depth(p) > .3f && depth(p) < .6f && depth(p + toDeep(p) * 40.f) > 3; });
    const vec2 out = toDeep(shore);
    air({-.9f, .436f}, 4, .3f);
    when(2026, 8, 4, 15);

    if (part == "foot")
    {
        // ---- On foot ----
        go(start, {-.77f, .64f});
        snap("01_start");
        in.forward = true, play(2), in.sprint = true, mouse(6, 1, 2), snap("02_running");
        in = CInput(), in.crouch = true, in.left = true, play(1), snap("03_crouching");
        in = CInput(), in.jump = true, play(.3f), in.jump = false, snap("04_jumping"), play(1);
        vec2 slope = start; // The steepest place around
        for (float x = -600; x <= 600; x += 10)
            for (float z = -600; z <= 600; z += 10)
                if (const vec2 p = start + vec2(x, z); depth(p) < -5 && c->normalAt(p.x, p.y).y < c->normalAt(slope.x, slope.y).y) slope = p;
        printf("The slope there is %.2f\n", c->normalAt(slope.x, slope.y).y);
        go(slope, {0, -1}), in.forward = true, play(2), in.forward = false, in.backward = true, play(2), snap("05_slope");
        go(woods, {.87f, -.5f}, .1f), snap("06_woods");
        c->m_overlay->m_debugShowSSAOBlur = true, snap("07_ambient_occlusion"), c->m_overlay->m_debugShowSSAOBlur = false;
        go({11576, 8692}, {-.86f, -.5f}), in.forward = true, play(6), snap("08_bridge");
        c->m_overlay->m_drawCollision = true, snap("09_debug"), c->m_overlay->m_drawCollision = false;

        // ---- Gate, fences ----
        go({10435.2f, 9711}, {1, 0}), press(InputAction::Interact), play(.5f), snap("10_gate_closing"), play(2);
        press(InputAction::Interact), play(2), in.forward = true, play(1.5f), snap("11_through_gate");
        go({10435.2f, 9711}, {1, 0}), c->m_orbs->dropOrbs(40), play(1.5f); // Orbs in its way
        for (int i = 0; i < 3; ++i)
        {
            auto& orb = P.bodies().back();
            orb.position = orb.previous = {10437.2, c->heightAt(10437.2f, 9711) + orb.groundRadius + .02, 9711};
            orb.velocity = {}, orb.asleep = false;
            press(InputAction::Interact), play(.4f), snap("11_gate_and_orb_" + std::to_string(i)), play(1.5f);
        }

        // ---- Cursor ----
        in = CInput(), look({1, .3f}, -.2f);
        press(InputAction::ToggleCursor), play(.2f), snap("12_cursor");
        const auto pointed = c->screenToWorld(sameMouse);
        fprintf(numbers, "pointing at %.9g %.9g %.9g\n", pointed.x, pointed.y, pointed.z);
        press(InputAction::ToggleCursor);

        // ---- Water ----
        go(shore, out), snap("13_wading");
        in.forward = true, play(12), snap("14_swimming");
        in.crouch = true, play(4), snap("15_diving"), mouse(0, -8, 1), snap("16_looking_up");
        in = CInput(), look(out, -.15f), in.jump = true, play(4), snap("17_coming_up");
        in = CInput(), c->m_orbs->dropOrbs(60), play(3), snap("18_orbs_in_water");

    }
    if (part == "orbs")
    {
        // ---- Orbs ----
        go(field, {0, -1}), c->m_orbs->dropOrbs(150), play(2), snap("19_dropped");
        c->m_orbs->callOrbs(100), play(4), snap("20_called");
        P.toss({me.pos.x, me.pos.y, me.pos.z}, 60, 10), play(1), snap("21_tossed"), play(6), snap("22_settled");
        go({11874 + 150, 8309 - 40}, {-1, .2f}), play(3), snap("23_fancies");

        // ---- Character ----
        for (int kind = 0; kind < 3; ++kind)
        {
            const std::string name = std::to_string(24 + kind) + "_character_" + std::to_string(kind);
            go(field + vec2(-60.f * kind, 40), {0, -1});
            c->becomeCharacter(kind), play(1);
            in.forward = true, play(2), mouse(8, 0, 1), snap(name + "_hopping");
            in.special = true, play(3), snap(name + "_rolling");
            in.jump = true, play(.3f), in.jump = false, snap(name + "_jumping"), play(1);
            press(InputAction::CameraFurther), c->m_played->m_followCamera.style = 1, play(1), snap(name + "_camera"), c->m_played->m_followCamera.style = 0;
    }
    go(shore, out), c->becomeCharacter(0), play(.5f), in.forward = true, play(8), snap("27_character_swimming");

    }
    // ---- Vehicles ----
    for (auto [kind, name] : {std::pair("Walker", "28_walker"), {"Buggy", "29_buggy"}, {"Watercraft", "30_watercraft"}, {"Biplane", "31_biplane"}})
    {
        if (part != "land" && part != "sea") break;
        if ((part == "land") != (std::string(kind) == "Walker" || std::string(kind) == "Buggy")) continue;
        go(start, {0, 1});
        const auto parked = std::find_if(c->m_vehicles->m_vehicles.begin(), c->m_vehicles->m_vehicles.end(), [&](auto& v) { return v.model == Assets::Instance().getModel(kind); });
        if (parked == c->m_vehicles->m_vehicles.end())
        {
            printf("There is no %s\n", kind);
            return 1;
        }
        const int  index = parked - c->m_vehicles->m_vehicles.begin();
        const auto vehicle = [&]() -> Vehicle& { return *c->m_vehicles->m_vehicles[index].vehicle; };
        const auto at = [&] { return vec2(vehicle().position().x, vehicle().position().z); };
        c->becomeCharacter(index % 3), play(.5f);
        for (float side : {1.f, -1.f}) // Whichever side it can get in from
        {
            if (c->m_ride->m_riding != Riding::No) break;
            const vec2 ahead = vehicle().heading(), beside = at() + vec2(-ahead.y, ahead.x) * side * (vehicle().build().reach.x + .7f);
            auto& body = P.bodies()[E.getOrb(c->m_played->m_character).body];
            body.position = body.previous = {beside.x, std::max(c->heightAt(beside.x, beside.y), sea - .4f) + body.groundRadius + .02, beside.y};
            body.velocity = {};
            c->m_played->m_characterControl.reset(glm::normalize(at() - beside));
            play(.3f), press(InputAction::Interact);
        }
        if (c->m_ride->m_riding != Riding::Entering)
        {
            printf("Could not get into the %s\n", kind);
            return 1;
        }
        const std::string n = name;
        c->m_ride->m_fromCockpit = true;
        play(.3f), snap(n + "_getting_in"), play(3), snap(n + "_cockpit");
        in.forward = true;
        if (std::string(kind) == "Biplane")
        {
            in.sprint = true, play(6), mouse(0, -6, .5f), play(3), snap(n + "_flying");
            mouse(8, 0, 1.5f), snap(n + "_turning");
            press(InputAction::SwitchView), play(2), snap(n + "_behind");
            in.forward = in.sprint = false, in.stick = {.8f, .3f}, in.flying = {.8f, .3f}, play(1.5f), snap(n + "_by_hand"), in = CInput();
            in.behind = true, play(.5f), snap(n + "_looking_behind"), in.behind = false;
            play(12), snap(n + "_later"); // Far enough for other land to load
            continue;
        }
        if (std::string(kind) == "Watercraft") // It is moored with its bow to the shore
        {
            const vec2 away = toDeep(at());
            static_cast<Watercraft&>(vehicle()).m_yaw = std::atan2(-away.x, -away.y);
            c->m_ride->m_lookingTo = away;
        }
        play(3), in.right = true, mouse(5, 1, 1.5f), in.right = false, snap(n + "_driving");
        press(InputAction::SwitchView), play(2), in.left = true, play(1), snap(n + "_behind"), in.left = false;
        if (std::string(kind) == "Watercraft") in.crouch = true, play(4), snap(n + "_under"), in.crouch = false, in.jump = true, play(4), snap(n + "_up");
        else c->m_orbs->dropOrbs(40), play(3), snap(n + "_shoving");
        in = CInput(), press(InputAction::Interact), play(5), snap(n + "_left");
    }

    if (part == "sky")
    {
        // ---- Night, dusk, weather ----
        go(field, {0, -1});
        when(2026, 8, 4, 18.6), play(.5f), snap("32_dusk");
        when(2026, 8, 4, 23.5), play(.5f), snap("33_night_headlight");
        press(InputAction::ToggleHeadlight), snap("34_night_dark"), press(InputAction::ToggleHeadlight), press(InputAction::ToggleHeadlight);
        c->becomeCharacter(2), play(3), snap("35_night_character");
        go(shore, out), when(2026, 7, 29, 23.5), c->m_cloudCover = .1f, look({c->m_astroState.moonDirection.x, c->m_astroState.moonDirection.z}, 0), play(.3f), snap("36_night_sea");
        const float latitude = c->m_latitude, longitude = c->m_longitude;
        const auto towards = [&](const sf::Vector3f& way) { look({way.x, way.z}, std::asin(way.y)); };
        auto& lens = E.getCamera(c->m_camera);
        const float fov = lens.fovY;
        go(start, {1, 0});
        lens.fovY = glm::radians(9.f);
        when(2025, 3, 14, 3.4), towards(c->m_astroState.moonDirection), play(.1f), snap("37_eclipsed_moon");
        when(2026, 7, 29, 1.5), towards(c->m_astroState.moonDirection), play(.1f), snap("38_moon");
        c->m_latitude = 48.95f, c->m_longitude = -54.6f;
        when(2024, 4, 8, 16.2), towards(c->m_astroState.sunDirection), play(.1f), snap("39_eclipsed_sun");
        c->m_latitude = latitude, c->m_longitude = longitude, lens.fovY = fov;
        when(2026, 8, 4, 10), go(shore, out), c->m_cloudCover = .3f;
        c->m_weather.headFor(5, 5), play(8), snap("40_gale");
        c->m_weather.headFor(0, 3), play(5), snap("41_calm");
        look({0, -1}, .5f), play(.2f), snap("42_clouds");

        // ---- Over the edges of tiles ----
        for (int i = 0; i < 4; ++i) go(vec2(9000, 8000) + 700.f * vec2(i, i % 2), {1, .4f}), snap("43_tiles_" + std::to_string(i));

    }

    fprintf(numbers, "GL errors %d\n", glErrs);
    fclose(numbers);
    printf("GL errors %d\n", glErrs);
}
