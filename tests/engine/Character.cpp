/**
 * @file Character.cpp
 * @brief Playing as a character in the real game: moving, the camera behind it, water, props, and switching to walking.
 */

#include "Harness.h"

const sf::Vector2u testWindow{1280, 720};

int main()
{
    {
        TestGame g;
        auto c = g.camp;
        auto& E = c->m_entityManager;
        auto& P = c->m_orbs->m_orbPhysics;
        auto& in = E.getInput(c->m_player);
        auto pos = [&]() -> sf::Vector3f
        {
            return E.getTransform(c->m_player).pos;
        };
        auto cam = [&]() -> sf::Vector3f
        {
            return E.getTransform(c->m_camera).pos;
        };
        auto body = [&]() -> OrbBody&
        {
            return P.bodies()[E.getOrb(c->m_played->m_character).body];
        };
        auto still = [&]
        {
            in = CInput();
        };
        auto away = [&]
        {
            return std::hypot(cam().x - pos().x, cam().y - pos().y, cam().z - pos().z);
        };
        g.wait(1);

        ck("plays with the camera far behind",
           c->m_played->m_followCamera.style == 0 && c->m_played->m_followCamera.styles[0].distance == 20);
        c->m_played->m_followCamera.style = 1; // Closer by, for the checks and the pictures
        const std::size_t fancies = E.getEntities("orbFancy").size();
        ck("starts on foot without a character in the level", !c->m_played->m_playsCharacter);
        const auto start = pos();
        for (int kind = 0; kind < 3; kind++)
        {
            c->becomeCharacter(kind);
            g.wait(1.5f);
            const auto& orb = E.getOrb(c->m_played->m_character);
            printf("  %s: radius %.2f m\n", Assets::Instance().getOrbFancyName(kind).c_str(), orb.radius);
            ck("becomes a character of a sensible size",
               orb.speciesIdx == kind && orb.radius > .33f && orb.radius < .5f && orb.body >= 0);
            ck("which stands where the player was", std::hypot(pos().x - start.x, pos().z - start.z) < 1.f &&
                                                        std::abs(pos().y - c->heightAt(pos().x, pos().z)) < .15f);
            g.snap("character" + std::to_string(kind));
        }
        c->becomeCharacter(0); // Yaro, who rolls
        g.wait(.5f);
        int played = 0;
        for (auto& b : P.bodies()) played += b.owner == c->m_played->m_character;
        ck("there is only one of them", played == 1 && E.getEntities("orbFancy").size() == fancies + 1);
        for (int i = 0; i < 6; i++) g.act(InputAction::SwitchView), g.run(2);
        bool owned = true;
        for (int i = 0; i < int(P.bodies().size()); i++)
            owned &= E.hasOrb(P.bodies()[i].owner) && E.getOrb(P.bodies()[i].owner).body == i;
        ck("every orb still knows its body after switching back and forth", owned && c->m_played->m_playsCharacter);

        // An open, level place without company
        float X = 0, Z = 0;
        double best = 1e9;
        for (int i = -20; i < 20; i++)
            for (int j = -20; j < 20; j++)
            {
                const float x = start.x + i * 15, z = start.z + j * 15;
                double w = 0;
                for (int a = -3; a <= 3; a++)
                    for (int b = -3; b <= 3; b++) w = std::max(w, 1.0 - c->normalAt(x + a * 8, z + b * 8).y);
                bool prop = false;
                for (int a = -12; a <= 12; a += 2)
                    for (int b = -30; b <= 12; b += 2)
                        c->m_collision.forEachPropContact({x + a, c->heightAt(x + a, z + b) + .5f, z + b}, 1.5f,
                                                          [&](const glm::vec3&, float, float) { prop = true; });
                if (!prop && w < best && c->heightAt(x, z) > c->m_seaLevel + 3) best = w, X = x, Z = z;
            }
        auto put = [&](float x, float z, float yaw)
        {
            still();
            for (auto& b : P.bodies())
                if (b.owner != c->m_played->m_character && std::hypot(b.position.x - x, b.position.z - z) < 45)
                    b.position.y = c->heightAt(b.position.x += 100, b.position.z) + b.radius + 1;
            body().position = {x, c->heightAt(x, z) + .5, z};
            body().velocity = body().spin = glm::vec3(0);
            c->m_played->m_characterControl.reset({-std::sin(glm::radians(yaw)), -std::cos(glm::radians(yaw))});
            g.run(1);
            c->m_played->m_followCamera.place(c->m_ride->characterSubject(), glm::angleAxis(glm::radians(yaw), glm::vec3(0, 1, 0)));
            g.wait(.6f);
        };

        put(X, Z, 0);
        ck("the camera stands behind it", std::abs(away() - 5) < .8f && cam().z > pos().z + 3);
        in.forward = true;
        g.wait(1);
        float lowest = 1e9f, highest = -1e9f;
        sf::Clock clock;
        while (clock.getElapsedTime().asSeconds() < 2)
        {
            g.run(1);
            const float over = cam().y - c->heightAt(pos().x, pos().z);
            lowest = std::min(lowest, over), highest = std::max(highest, over);
        }
        g.snap("running");
        printf("  ran %.1f m; camera height varies by %.2f m\n", Z - pos().z, highest - lowest);
        ck("W goes away from the camera", Z - pos().z > 10 && std::abs(pos().x - X) < 2);
        ck("which hardly shakes the picture", highest - lowest < .5f);
        still();

        put(X, Z, 0);
        in.special = in.forward = true;
        g.wait(1.6f);
        g.snap("rolling");
        printf("  rolls at %.1f m/s, camera %.1f m away\n", glm::length(body().velocity), away());
        ck("the special move rolls",
           glm::length(body().velocity) > 6 && c->m_played->m_characterControl.isRolling() && glm::length(body().spin) > 10);
        ck("and the camera keeps up", away() < 7);
        still();
        g.wait(1.2f);
        ck("it stands up again", (body().orientation * glm::vec3(0, 1, 0)).y > .99f);

        put(X, Z, 0);
        in.right = true;
        g.wait(1);
        const float right = pos().x - X;
        printf("  D: %.1f m to the right\n", right);
        ck("D goes right", right > 3);
        ck("still facing ahead, with the camera behind",
           c->m_played->m_characterControl.heading().y < -.99f && std::abs(c->m_played->m_followCamera.m_yaw) < .02f);
        still();

        put(X, Z, 0);
        in.backward = true;
        g.wait(1);
        ck("S backs up, facing ahead",
           pos().z - Z > 3 && c->m_played->m_characterControl.heading().y < -.99f && std::abs(c->m_played->m_followCamera.m_yaw) < .02f);
        still();

        // The mouse turns the character by as much as it does on foot, and the camera goes along
        put(X, Z, 0);
        in.mouseDelta = {300, 0};
        g.run(4);
        ck("the mouse turns the character", std::abs(c->m_played->m_characterControl.heading().x - std::sin(.6f)) < .02f);
        ck("but not the camera", std::abs(c->m_played->m_followCamera.m_yaw) < .1f);
        in.forward = true;
        g.wait(1.5f);
        ck("W goes where the character faces", std::abs(std::atan2(pos().x - X, Z - pos().z) - .6f) < .1f);
        g.wait(3);
        ck("the camera comes round behind it", std::abs(c->m_played->m_followCamera.m_yaw + .6f) < .1f);
        still();

        // Pulling the mouse back raises the camera, and pushing it sinks it, both gradually
        put(X, Z, 0);
        const auto over = [&]
        {
            return cam().y - c->heightAt(cam().x, cam().z);
        };
        const auto steps = [&](int count)
        {
            float quickest = 0;
            for (int i = 0; i < count; i++)
            {
                const float was = c->m_played->m_followCamera.m_pitch;
                c->sMovement(1 / 60.f);
                c->updateCamera(1 / 60.f);
                quickest = std::max(quickest, std::abs(c->m_played->m_followCamera.m_pitch - was));
            }
            return quickest;
        };
        steps(120);
        const float usual = over(), level = c->m_played->m_followCamera.m_pitch;
        in.mouseDelta = {0, 400};
        const float start1 = steps(1);
        const float most = std::max(start1, steps(17));
        const float half = over();
        steps(60);
        const float high = over();
        printf("  mouse back: %.1f m up, %.1f after 0.3 s, then %.1f; first frame %.1f degrees, quickest %.1f\n", usual,
               half, high, glm::degrees(start1), glm::degrees(most));
        ck("pulling the mouse back raises the camera", high > usual + 1 && c->m_played->m_followCamera.m_pitch < level - .35f);
        ck("soon", half > usual + (high - usual) * .5f);
        ck("but smoothly", start1 < .01f && most < .025f);
        in.mouseDelta = {0, -5000};
        steps(120);
        printf("  mouse forward: %.2f m up\n", over());
        ck("pushing it sinks the camera, but not into the ground", over() < usual - .5f && over() > .3f);
        in.mouseDelta = {0, 100};
        steps(60);
        ck("and it answers at once on the way back", c->m_played->m_followCamera.m_pitch < -.08f);
        c->m_played->m_followCamera.m_tiltGoal = 0;
        in.mouseDelta = {400, 120};
        steps(60);
        ck("wandering a little while turning does not tilt it", c->m_played->m_followCamera.m_tiltGoal == 0);

        // Turning to face the camera: it goes round at its own pace, one way, and stops there
        put(X, Z, 0);
        in.mouseDelta = {1571, 0};
        float quickest = 0, before = 0, round = 0;
        bool back = false;
        for (int i = 0; i < 900; i++)
        {
            c->sMovement(1 / 60.f);
            c->updateCamera(1 / 60.f);
            const float turn = std::remainder(c->m_played->m_followCamera.m_yaw - before, 6.2831853f);
            before = c->m_played->m_followCamera.m_yaw;
            back |= turn * round < -1e-6f && std::abs(round) > .05f;
            round += turn;
            quickest = std::max(quickest, std::abs(turn) * 60);
        }
        printf("  facing the camera: it went round by %.0f degrees, at most %.2f rad/s\n", glm::degrees(round),
               quickest);
        ck("it goes round to the back of a character that stands still", std::abs(std::abs(round) - 3.1416f) < .1f);
        ck("calmly and without turning back", quickest < .6f && !back);

        // Turning round takes the body a moment, and the lamp must not run ahead of it
        put(X, Z, 0);
        const auto bodyYaw = [&]
        {
            const glm::vec3 f = E.getTransform(c->m_played->m_character).orientation() * glm::vec3(0, 0, -1);
            return std::atan2(-f.x, -f.z);
        };
        float apart = 0, lag = 0;
        in.mouseDelta = {785, 0};
        for (int i = 0; i < 60; i++)
        {
            c->sMovement(1 / 60.f);
            c->updateCamera(1 / 60.f);
            const auto h = c->m_played->m_characterControl.heading();
            apart = std::max(apart, std::abs(std::remainder(bodyYaw() - c->m_played->m_lampYaw, 6.2831853f)));
            lag = std::max(lag, std::abs(std::remainder(std::atan2(-h.x, -h.y) - c->m_played->m_lampYaw, 6.2831853f)));
        }
        printf("  turning: lamp up to %.0f degrees off the body, %.0f off the wish\n", glm::degrees(apart),
               glm::degrees(lag));
        ck("the headlamp turns with the body", apart < .45f && lag > .8f);
        const float hour = c->m_gameTimeOfDay;
        c->m_gameTimeOfDay = 23.5f;
        g.wait(1);
        g.snap("lamp_behind");
        in.special = in.left = true;
        g.wait(1);
        const glm::vec2 faces = c->m_played->m_characterControl.heading();
        const float off = std::remainder(std::atan2(-faces.x, -faces.y) - c->m_played->m_lampYaw, 6.2831853f);
        printf("  rolling to the side: facing %.2f %.2f, lamp %.3f rad off\n", faces.x, faces.y, off);
        ck("and keeps pointing where it faces in a roll to the side",
           std::abs(off) < .05f && c->m_played->m_characterControl.isRolling());
        c->m_gameTimeOfDay = hour;
        still();

        for (int i = 0; i < int(c->m_played->m_followCamera.styles.size()); i++)
        {
            c->m_played->m_followCamera.style = i;
            const auto& style = c->m_played->m_followCamera.styles[i];
            put(X, Z, 0);
            in.forward = true;
            in.mouseDelta = {300, 0};
            g.wait(1.5f);
            g.snap(std::string("camera_") + style.name);
            printf("  %s: %.1f m away, turned %.0f degrees in 1.5 s\n", style.name, away(),
                   glm::degrees(-c->m_played->m_followCamera.m_yaw));
            ck("a camera keeps its distance", std::abs(away() - style.distance) < 1.6f);
            ck("and turns if it should",
               style.swing > 0 ? c->m_played->m_followCamera.m_yaw < -.2f : std::abs(c->m_played->m_followCamera.m_yaw) < .02f);
            still();
        }
        c->m_played->m_followCamera.style = 1;
        put(X, Z, 0);
        for (int i = 0; i < 20; i++)
            c->sDoAction(Action(InputAction::MouseWheelScroll, "START", 1.f, sf::Vector2i(0, 0)));
        g.wait(1.5f);
        ck("the wheel brings it closer", away() < 3.2f);
        c->m_played->m_followCamera.scale = 1;

        // Downhill, where the slope rises behind the camera
        float hx = X, hz = Z, steep = 0;
        for (int i = -40; i < 40; i++)
            for (int j = -40; j < 40; j++)
            {
                const float x = start.x + i * 12, z = start.z + j * 12;
                const float fall = (c->heightAt(x, z + 6) - c->heightAt(x, z - 6)) / 12;
                if (fall > steep && fall < .6f && c->heightAt(x, z - 30) > c->m_seaLevel + 2)
                    steep = fall, hx = x, hz = z;
            }
        put(hx, hz, 0);
        g.wait(1.5f);
        printf("  on a slope of %.0f degrees: camera %.1f m away\n", glm::degrees(std::atan(steep)), away());
        ck("the camera keeps its distance downhill", away() > 3.8f);
        g.snap("downhill");
        c->m_played->m_characterControl.reset({0, 1});
        g.wait(2);
        g.snap("uphill");
        ck("and uphill", away() > 3.8f);

        // A fence: a hop should not clear it, a jump should
        const Model* fence = nullptr;
        glm::vec3 at{};
        for (auto& group : c->m_placedProps->m_propGroups)
            for (auto& p : group.placed)
            {
                const auto& box = group.model->colliders();
                if (fence || box.size() != 1 || std::abs(p.stretchAndRise.y) > .15f) continue;
                glm::vec2 low(1e9f), high(-1e9f);
                for (const glm::vec2& corner : box[0].outline)
                    low = glm::min(low, corner), high = glm::max(high, corner);
                if (high.x - low.x < 1.9f || high.y - low.y > .3f || box[0].top < 1) continue;
                fence = group.model;
                at = glm::vec3(p.positionAndScale);
                break;
            }
        for (const bool jumps : {false, true})
        {
            if (!fence) break;
            // Find which way it runs by feeling for it
            glm::vec2 along(0);
            for (int a = 0; a < 360; a += 2)
            {
                const glm::vec2 d(std::cos(glm::radians(float(a))), std::sin(glm::radians(float(a))));
                bool hit = false;
                c->m_collision.forEachPropContact({at.x + d.x * 1.2f, at.y + .6f, at.z + d.y * 1.2f}, .02f,
                                                  [&](const glm::vec3&, float, float) { hit = true; });
                if (hit) along = d;
            }
            const glm::vec2 across(-along.y, along.x), middle = glm::vec2(at.x, at.z) + along * 1.2f;
            const glm::vec2 from = middle - across * 3.f;
            put(from.x, from.y, glm::degrees(std::atan2(-across.x, -across.y)));
            in.forward = true;
            for (int i = 0; i < 600; i++)
            {
                const float left = glm::dot(middle - glm::vec2(pos().x, pos().z), across);
                if (jumps && left < 1.7f) in.jump = true;
                g.run(1);
                if (jumps && left < 0) break;
            }
            g.snap(jumps ? "fence_jumped" : "fence_hopped");
            const float past = glm::dot(glm::vec2(pos().x, pos().z) - middle, across);
            printf("  %s: %.1f m past the fence\n", jumps ? "jumping" : "hopping", past);
            ck(jumps ? "a jump clears a fence" : "hopping does not get it over a fence", jumps ? past > 0 : past < 0);
        }
        ck("there was a fence to try", fence);
        still();

        // A gate, from in front of it
        ck("there is a gate", !c->m_gates->m_gates.empty());
        auto& gate = c->m_gates->m_gates[0];
        const float turned = glm::radians(gate.closedYaw);
        const glm::vec2 along(std::cos(turned), -std::sin(turned)), across(-along.y, along.x);
        const glm::vec2 front = glm::vec2(gate.hinge.x, gate.hinge.z) + along * (gate.length * .5f) - across * 1.3f;
        put(front.x, front.y, 0);
        c->m_played->m_characterControl.reset(across);
        g.act(InputAction::Interact);
        g.wait(3.5f);
        ck("E closes the open gate it faces", std::abs(gate.angle) < 1);
        in.interact = false;
        g.act(InputAction::Interact);
        g.wait(3.5f);
        ck("and opens it again", std::abs(std::abs(gate.angle) - 90) < 1);
        still();

        // Trees: the camera must not end up in one
        glm::vec3 tree{};
        for (auto& group : c->m_placedProps->m_propGroups)
            for (auto& p : group.placed)
                if (group.model->colliders().size() && group.model->colliders()[0].top > 2.f &&
                    group.model->colliders()[0].outline.size() > 4)
                    tree = glm::vec3(p.positionAndScale);
        put(tree.x, tree.z - 2.2f, 0); // Looking north, with the tree right behind
        g.wait(1);
        bool inside = false;
        c->m_collision.forEachPropContact(glm::vec3(cam().x, cam().y, cam().z), .1f,
                                          [&](const glm::vec3&, float, float) { inside = true; });
        printf("  camera %.1f m away with a tree behind the character\n", away());
        ck("the camera stays out of a tree", !inside);
        g.snap("tree_behind");

        // The sea
        float sx = 0, sz = 0;
        bool found = false;
        for (int k = 0; k < 60000 && !found; k++)
        {
            const float a = k * .7f, r = k * .05f, x = start.x + r * std::cos(a), z = start.z + r * std::sin(a);
            const float depth = c->m_seaLevel - c->heightAt(x, z);
            found = depth > 2.5f && c->m_terrainStreamer->getTileData(WorldCoordinates::Square::worldPosToAbsoluteTile(
                                        {x, z}, c->m_terrainStreamer->getOriginTile()));
            if (found) sx = x, sz = z;
        }
        put(sx, sz, 0);
        body().position.y = c->m_seaLevel + 1;
        g.wait(3);
        ck("it floats in the sea",
           c->m_played->m_characterControl.isSwimming() && std::abs(body().position.y - c->seaAt(pos().x, pos().z).height) < .6f);
        const auto from = pos();
        in.forward = true;
        g.wait(3);
        g.snap("swimming");
        printf("  swam %.1f m in 3 s\n", std::hypot(pos().x - from.x, pos().z - from.z));
        ck("and swims", std::hypot(pos().x - from.x, pos().z - from.z) > 3);
        ck("the camera stays above the water", cam().y > c->seaAt(cam().x, cam().z).height);
        still();

        put(X, Z, 0);
        g.act(InputAction::SwitchView);
        g.wait(1);
        ck("V goes back to walking", !c->m_played->m_playsCharacter && E.getEntities("orbFancy").size() == fancies &&
                                         std::abs(cam().y - c->heightAt(pos().x, pos().z) - 1.72f) < .3f);
        in.forward = true;
        const auto walk = pos();
        g.wait(1);
        ck("and walking still works", std::hypot(pos().x - walk.x, pos().z - walk.z) > 4);
        ck("no OpenGL errors", glErrs == 0);
    }
    return failures ? 1 : 0;
}
