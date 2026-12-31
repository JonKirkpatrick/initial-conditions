/**
 * @file FiresAndFireflies.h
 * @brief The campfires among the props, and the fireflies around the player: their light, their looks and their sound.
 */

#pragma once

#include "audio/FireSound.h"
#include "environment/Campfire.h"
#include "environment/Cover.h"
#include "environment/Fireflies.h"
#include "environment/SmallLights.h"
#include "renderer/Glows.h"

#include <cstddef>
#include <glm/glm.hpp>
#include <vector>

class Animals;
class Characters;
class Land;
class PlacedProps;
class Vehicles;

/**
 * @brief Lets every placed `Campfire` prop burn, and fireflies come out at dusk.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class FiresAndFireflies
{
public:
    static constexpr float CLEARING = 2.6f; ///< Metres of bare ground around a fire.

    /** @brief What there is in the world. All of it must outlive this. */
    struct Surroundings
    {
        const Land&        land;
        PlacedProps&       props;
        Characters&        characters;
        const Animals&     animals;
        const Vehicles&    vehicles;
    };

    explicit FiresAndFireflies(const Surroundings& surroundings);

    FiresAndFireflies(const FiresAndFireflies&) = delete;
    FiresAndFireflies& operator=(const FiresAndFireflies&) = delete;

    struct View
    {
        glm::vec3 player;
        glm::vec3 camera;
        glm::vec2 facing;       ///< World X and Z the camera looks in.
        float     daylight;     ///< 0 at night, 1 in full daylight.
        glm::vec2 wind;         ///< Metres per second along X and Z.
        bool      isUnderwater; ///< The camera.
    };

    /** @brief Moves on, once the camera and everybody else are where they will be for this frame. */
    void update(float dt, const View& view);

    /** @brief The nearest fires, for LightingPass. */
    const std::vector<PointLight>& lights() const { return m_lights; }

    /** @brief Whoever stands between the nearest fire and what it shines on. */
    const std::vector<LightBlocker>& blockers() const { return m_blockers; }

    /** @brief Draws flames, embers and fireflies over the finished sea. See Glows::draw(). */
    void draw(GLuint depth) const { m_glows.draw(m_shining, depth); }

    /** @brief Falls silent until the next update. */
    void pause() { m_sound.pause(); }

    const std::vector<Campfire>& fires() const { return m_fires; }
    const Fireflies& fireflies() const { return m_fireflies; }

private:
    void findFires();
    void findBlockers();

    Surroundings              m_world;
    CampfireKind              m_kind;
    std::vector<Campfire>     m_fires;
    Fireflies                 m_fireflies;
    std::vector<PointLight>   m_lights;
    std::vector<LightBlocker> m_blockers;
    std::vector<Glow>         m_shining;
    Glows                     m_glows;
    FireSound                 m_sound;
    double                    m_time = 0.0;
};
