/**
 * @file Hares.h
 * @brief The hares that live on the land.
 */

#pragma once

#include "ecs/ComponentTypes.hpp"
#include "environment/EyeBehaviour.h"
#include "environment/Hare.h"
#include "renderer/Model.h"
#include "renderer/OrbInstanceBuffer.h"

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <memory>
#include <random>
#include <vector>

class CollisionWorld;
class Land;

/**
 * @brief Brings hares into the world, lets them live there, and draws them.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class Hares
{
public:
    static constexpr float SEEN = 400.0f; ///< Metres. Further off a hare is only a few pixels, and is left out.

    /** @param land,collision Both must outlive it. */
    Hares(const Land& land, const CollisionWorld& collision);
    ~Hares();

    Hares(const Hares&) = delete;
    Hares& operator=(const Hares&) = delete;

    /** @brief Spreads some around a place, as soon as the land there has loaded. */
    void scatter(int count, glm::vec2 centre);

    /** @brief Puts some in rows ahead of a place, facing it. */
    void drop(int count, glm::vec2 place, glm::vec2 ahead);

    /** @brief What they take notice of. */
    struct View
    {
        glm::vec3 feet;     ///< Of the player.
        glm::vec3 face;     ///< Of the player.
        glm::vec3 camera;
        float     daylight; ///< 0 at night, 1 in full daylight.
    };

    /** @brief Moves those that are near enough for it to show, and gets all of them ready for drawing. */
    void update(float dt, const View& view);

    /**
     * @brief Draws them with the current program.
     * @param reach Metres from the camera.
     */
    void draw(float reach = SEEN) const;

    /** @brief Draws their eyes, with a program of its own. */
    void drawEyes() const;

    /** @brief One of them. */
    struct Resident
    {
        Hare  hare;
        CEyes eyes;
        float distance = 0.0f; ///< Metres from the camera.
    };

    std::vector<Resident>&       all()       { return m_hares; }
    const std::vector<Resident>& all() const { return m_hares; }

private:
    static constexpr std::size_t MOST_EYES = 2048;

    void placeWaiting();
    void add(glm::vec2 place, glm::vec2 heading);
    Hare::World worldFor(const Hare* hare) const; ///< Without the player.
    void updateEyes(Resident& resident, const View& view, float dt);
    void collectForDrawing();
    void buildEyeball();

    const Land&           m_land;
    const CollisionWorld& m_collision;
    const Model*          m_model; ///< Null if it could not be loaded. Then there are no hares.
    Hare::Frame           m_frame;
    int                   m_species;
    std::mt19937          m_rng{ 1497 };

    struct Waiting { glm::vec2 centre; int tries; };
    std::vector<Waiting>  m_waiting;
    std::vector<Resident> m_hares;
    EyeBehaviour          m_eyeBehaviour;

    std::unique_ptr<ModelHerd> m_herd;
    std::vector<int>           m_parts;     ///< For each object of the model, which part of a hare it is, or -1.
    std::vector<ModelInstance> m_places;
    std::vector<float>         m_distances; ///< Of those that are drawn, the nearest first.

    GLuint  m_eyeProgram;
    GLuint  m_eyeVAO = 0, m_eyeVBO = 0, m_eyeEBO = 0;
    GLsizei m_eyeIndexCount = 0;
    std::vector<OrbData> m_eyeData;
    OrbInstanceBuffer    m_eyeInstances{ MOST_EYES };
};
