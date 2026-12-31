/**
 * @file Harness.h
 * @brief What every engine test shares: the real game in a hidden window, and ways to check it.
 *
 * The tests are compiled with -fno-access-control, so they can look inside any class. run.py links
 * them with a GameEngine whose window stays hidden and which calls frameHook() every frame.
 */

#pragma once

#include <GL/glew.h>
#include <SFML/Audio.hpp>
#include <SFML/Graphics.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <future>
#include <map>
#include <memory>
#include <random>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <glm/gtc/type_ptr.hpp>

#include "audio/AudioManager.h"
#include "core/Assets.h"
#include "core/GameEngine.h"
#include "environment/Heading.h"
#include "renderer/Camera.h"
#include "scenes/Scene_IC_Camp.h"

extern const sf::Vector2u testWindow; ///< Size of the hidden window. Every test sets it.

inline int         glErrs   = 0; ///< OpenGL errors so far.
inline int         failures = 0;
inline std::string shot;         ///< Name for a picture of the next frame, or empty.

/** @brief Prints the result of one check. */
inline void ck(const char* name, bool passed)
{
    printf("%s  %s\n", passed ? "PASS" : "FAIL", name);
    fflush(stdout);
    failures += !passed;
}

/** @brief Saves pixels read from OpenGL to the pictures folder. */
inline void savePicture(std::vector<unsigned char> pixels, sf::Vector2u size, const std::string& name)
{
    for (size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
    sf::Image image(size, pixels.data());
    image.flipVertically();
    (void)image.saveToFile("../pictures/" + name + ".png");
}

/** @brief Called by the engine after drawing each frame. */
void frameHook(GameEngine& engine)
{
    while (GLenum error = glGetError())
        if (glErrs++ < 5) printf("GL error %x\n", error);

    if (shot.empty()) return;
    const sf::Vector2u         size = engine.m_window.getSize();
    std::vector<unsigned char> pixels(size.x * size.y * 4);
    glReadPixels(0, 0, size.x, size.y, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    savePicture(std::move(pixels), size, shot);
    shot.clear();
}

/** @brief The game, already past the menu, silent, and at noon. */
struct TestGame : GameEngine
{
    std::shared_ptr<Scene_IC_Camp> camp;

    TestGame()
        : GameEngine("assets.txt")
    {
        sf::Listener::setGlobalVolume(0);
        AudioManager::Instance().music.setMuted(true);
        AudioManager::Instance().sfx.setMuted(true);
        m_window.setVerticalSyncEnabled(false);
        m_bindings.feel.orbits = false; // Most tests turn the character, and then go ahead. Orbiting.cpp has the other way
        run();
        act(InputAction::Play); // New Game
        act(InputAction::Play); // And the first location: St. John's
        run(10);
        camp = std::dynamic_pointer_cast<Scene_IC_Camp>(currentScene());
        camp->m_gameTimeOfDay = 12;
    }

    void act(std::string_view action) { currentScene()->doAction(Action(std::string(action), "START")); }

    void run(int frames = 4)
    {
        while (frames--) update();
    }

    /** @brief Runs for some seconds of real time. */
    void wait(float seconds)
    {
        sf::Clock clock;
        while (clock.getElapsedTime().asSeconds() < seconds) run(1);
    }

    /** @brief Drops a ball that nobody steers, such as another player's character, with its centre at a place. */
    SoAEntityHandle ball(const glm::dvec3& centre, float radius = 0.43f, const glm::vec3& velocity = glm::vec3(0.0f))
    {
        const auto e = camp->m_characters->add(0, radius, sf::Vector3f(0, 0, 0), {0, -1});
        camp->m_characters->joinPhysics(e);
        BallBody& body = camp->m_characters->m_physics.bodies()[camp->m_entityManager.getBall(e).body];
        body.position = body.previous = centre;
        body.velocity = velocity;
        return e;
    }

    void snap(const std::string& name)
    {
        shot = name;
        run(1);
    }
};
