/**
 * @file PinnedAtFence.cpp
 * @brief An orb that pins someone against a fence must not get them through it.
 */

#include "environment/OrbPhysics.h"
#include "environment/CollisionWorld.cpp"
#include <cstdio>
using namespace std;

int bad = 0;

void ck(const char* name, bool ok)
{
    printf("%s  %s\n", ok ? "PASS" : "FAIL", name);
    bad += !ok;
}

const float X = 10400, Z = 9700, DT = 1 / 60.f;
const CollisionWorld::Body BODY{ .radius = .65f, .feet = 0, .head = 1.8f };

/// Adds a straight piece of fence, 2 m long and 10 cm thick, that starts at a place.
void addPiece(CollisionWorld& w, float x, float z, float yaw)
{
    ModelCollider m;
    m.outline = convexOutline({{0, -.05f}, {0, .05f}, {2, .05f}, {2, -.05f}});
    m.top     = 1.2f;
    w.addProp(m, ModelInstance::make({X + x, 0, Z + z}, glm::angleAxis(yaw, glm::vec3(0, 1, 0)), 1));
}

int main()
{
    {
        // Two sides of a pen, along +X and +Z from a corner. Orbs of all sizes roll after whoever walks at them
        CollisionWorld w;
        for (int i = 0; i < 20; i++) // Too long to get around
        {
            addPiece(w, 2.f * i, 0, 0);
            addPiece(w, 0, 2.f * i, glm::radians(-90.f));
        }
        struct Press { const char* name; float overlap, speed; }; // Metres into them, and metres per second
        for (const Press& press : { Press{"an orb pushes nobody through a fence", .05f, 4}, Press{"nor does one that presses hard", .5f, 8} })
        {
            int walks = 0, through = 0;
            for (float along : {1.f, 1.7f, 2.4f, 4.f})
                for (float turn : {-35.f, 0.f, 35.f})
                    for (float radius : {.35f, .7f, 1.f, 1.5f})
                        for (int side = 0; side < 16; side++)
                        {
                            const float around = glm::radians(side * 22.5f), heading = glm::radians(turn);
                            glm::vec2 at(X + along, Z + 1.5f);
                            glm::vec2 orb = at + (radius + BODY.radius + .3f) * glm::vec2(cos(around), sin(around));
                            if (orb.x < X + radius || orb.y < Z + radius) continue; // It starts inside as well
                            const glm::vec2 pace = 6.f * glm::vec2(sin(heading), -cos(heading));
                            walks++;
                            for (int i = 0; i < 150; i++)
                            {
                                // It keeps pressing
                                const glm::vec2 gap = at - orb;
                                const float away = glm::length(gap) - (radius + BODY.radius - press.overlap);
                                if (glm::length(gap) > .001f) orb += gap / glm::length(gap) * glm::clamp(away, -press.speed * DT, press.speed * DT);
                                orb = glm::max(orb, glm::vec2(X, Z) + radius + .05f); // The fence stops it too
                                w.clearMovers();
                                w.addMover({{orb.x, radius, orb.y}, glm::mat3(radius)});
                                glm::vec3 velocity(pace.x, 0, pace.y);
                                const auto end = w.slide({at.x, at.y}, {at.x + pace.x * DT, at.y + pace.y * DT}, DT, BODY, velocity);
                                at = {end.x, end.y};
                                if (at.x < X || at.y < Z) { through++; break; }
                            }
                        }
            printf("  %d of %d walks lead through the fence\n", through, walks);
            ck(press.name, walks > 300 && through == 0);
        }
    }
    {
        // Between two fences that are too close together there is no room, so they do not hold anybody
        CollisionWorld w;
        addPiece(w, 0, 0, 0);
        addPiece(w, 0, 1, 0);
        glm::vec2 at(X + 1, Z + .5f);
        for (int i = 0; i < 120; i++)
        {
            glm::vec3 velocity(6, 0, 0);
            const auto end = w.slide({at.x, at.y}, {at.x + 6 * DT, at.y}, DT, BODY, velocity);
            at = {end.x, end.y};
        }
        ck("nobody is stuck where they do not fit", at.x > X + 3);
    }
    return bad != 0;
}
