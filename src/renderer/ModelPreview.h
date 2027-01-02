/**
 * @file ModelPreview.h
 * @brief One model by itself on a piece of lawn, to look at from all sides.
 */

#pragma once

#include "renderer/Model.h"

#include <GL/glew.h>
#include <glm/glm.hpp>
#include <memory>
#include <string>

/**
 * @brief Draws a model that isn't in the world into a texture, with the sun and its shadow.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class ModelPreview
{
public:
    /// Where the camera is.
    struct View
    {
        float around = 0.6f;  ///< Radians: 0 looks from the south, and it goes counterclockwise as seen from above.
        float up     = 0.35f; ///< Radians above the ground.
        float away   = 1.0f;  ///< 1 shows all of it.

        void keepInside();
    };

    ModelPreview();
    ~ModelPreview();
    ModelPreview(const ModelPreview&) = delete;
    ModelPreview& operator=(const ModelPreview&) = delete;

    /**
     * @brief Loads another one.
     * @param front The side that the sun is to shine on, as View::around.
     * @return `false`, after printing the reason, if the file can't be used.
     */
    bool show(const std::string& path, float front = 0.0f);
    void clear() { m_model.reset(); }
    bool isEmpty() const { return m_model == nullptr; }

    void render(const View& view, glm::ivec2 size);
    GLuint texture() const { return m_texture; } ///< Its bottom row comes first.

private:
    /// A model and its vertex array.
    struct Drawn
    {
        Model  model;
        GLuint vao = 0;
        ~Drawn() { glDeleteVertexArrays(1, &vao); }
        void prepare();
        void draw() const;
    };

    void resize(glm::ivec2 size);

    GLuint m_program;
    std::unique_ptr<Drawn> m_model, m_ground;
    float  m_front = 0.0f;
    float  m_reach = 1.0f; ///< Metres from its middle that the camera has to see.
    glm::ivec2 m_size{ 0 };
    GLuint m_smoothFramebuffer = 0, m_smoothColour = 0, m_smoothDepth = 0; ///< With several samples for each pixel.
    GLuint m_framebuffer = 0, m_texture = 0;
    GLuint m_shadowFramebuffer = 0, m_shadow = 0;
};
