/**
 * @file EyePass.h
 * @brief Draws the eyes of everyone whose body is a model.
 */

#pragma once
#include "ecs/ComponentTypes.hpp"
#include "renderer/OrbInstanceBuffer.h"

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

/**
 * @brief Balls that look about and blink, like those of the orbs.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class EyePass {
public:
    /// What does not change about a pair of eyes.
    struct Pair {
        int       species = 0;      ///< For their colours, in species.json or one that Assets adds.
        glm::vec3 lids{ 1.0f };     ///< Colour, as the skin or fur around the eyes.
        float     radius  = 0.08f;  ///< Metres.
        float     outward = 0.55f;  ///< Radians each eye faces away from the way ahead.
    };

    EyePass();
    ~EyePass();
    EyePass(const EyePass&) = delete;
    EyePass& operator=(const EyePass&) = delete;

    /**
     * @brief Collects a pair for this frame. Those that no longer fit are left out.
     * @param middle Between the two, in the world.
     * @param apart Metres from there to either of them.
     * @param head Which way the head is turned.
     */
    void add(const Pair& pair, const glm::vec3& middle, float apart, const glm::quat& head, const CEyes& eyes);

    void clear();        ///< Before the first add() of a frame.
    void upload();       ///< After the last one.
    void draw() const;   ///< With a program of its own.
    int  count() const { return m_instances.count(); } ///< Eyes, not pairs.

private:
    static constexpr std::size_t MOST = 2048;
    static constexpr int MOST_SPECIES = 128; // As in animalEye.frag

    GLuint  m_program;
    GLuint  m_vao = 0, m_vbo = 0, m_ebo = 0;
    GLsizei m_indexCount = 0;
    std::vector<OrbData>   m_data;
    std::vector<glm::vec3> m_lids; ///< By species.
    OrbInstanceBuffer      m_instances{ MOST };
};
