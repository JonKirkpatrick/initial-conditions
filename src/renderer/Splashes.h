/**
 * @file Splashes.h
 * @brief Rings, foam and drops where things hit the sea or move through it.
 */

#pragma once

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <random>
#include <vector>

/**
 * @brief Draws rings into a map around the camera, which ocean.frag turns into slopes and foam.
 *
 * Overlapping rings of something that moves add up to a wake. Must be created and destroyed while
 * the window's OpenGL context is active.
 */
class Splashes
{
public:
    static constexpr float REACH = 64.0f; ///< Metres from the camera within which rings show.

    Splashes();
    ~Splashes();

    Splashes(const Splashes&) = delete;
    Splashes& operator=(const Splashes&) = delete;

    /**
     * @brief Something hits the water.
     * @param place On the surface.
     * @param size Its radius in metres.
     * @param speed How fast it goes in, in metres per second.
     */
    void splash(const glm::dvec3& place, float size, float speed);

    /** @brief Something in the water moves at a speed. Call once for every ring it should leave. */
    void stir(const glm::dvec3& place, float size, float speed);

    /** @brief Spreads the rings, and lets the drops fall. */
    void update(float dt);

    /** @brief Draws the map of rings. Leaves the window's framebuffer bound. */
    void renderMap(const glm::vec2& cameraXZ);

    /** @brief Gives the current program the map. */
    void bind(int unit) const;

    /** @brief Draws the drops, over a finished sea and its depth. */
    void drawDrops(const glm::vec3& nightAmbientFloor) const;

    int ringCount() const { return static_cast<int>(m_rings.size()); }
    int dropCount() const { return static_cast<int>(m_drops.size()); }

private:
    struct Ring
    {
        glm::dvec2 place;
        float size;     ///< Radius that it starts with.
        float strength; ///< Slope of its steepest part.
        float foam;     ///< 0 to 1.
        float life;     ///< Seconds.
        float age = 0.0f;
    };

    struct Drop
    {
        glm::vec3 position;
        float     size;
        glm::vec3 velocity;
        float     surface; ///< Height of the water it falls back into.
    };

    void addRing(const Ring& ring);

    std::vector<Ring> m_rings;
    std::vector<Drop> m_drops;
    std::mt19937      m_rng{ 31 };
    glm::vec2         m_centre{ 0.0f }; ///< Of the map.
    bool              m_mapIsEmpty = false;

    GLuint m_ringProgram = 0;
    GLuint m_dropProgram = 0;
    GLuint m_map         = 0; ///< RG: slope along world X and Z, B: foam.
    GLuint m_mapFBO      = 0;
    GLuint m_ringVAO     = 0;
    GLuint m_ringBuffer  = 0;
    GLuint m_dropVAO     = 0;
    GLuint m_dropBuffer  = 0;
};
