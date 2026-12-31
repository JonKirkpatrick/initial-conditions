#include "renderer/Glows.h"
#include "core/Assets.h"
#include "renderer/ShaderLocations.h"

Glows::Glows()
    : m_program(Assets::Instance().getGLProgram("Glow"))
{
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_buffer);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_buffer);
    for (int i = 0; i < 3; ++i)
    {
        glVertexAttribPointer(i, 4, GL_FLOAT, GL_FALSE, sizeof(Glow), reinterpret_cast<const void*>(i * sizeof(glm::vec4)));
        glEnableVertexAttribArray(i);
        glVertexAttribDivisor(i, 1);
    }
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

Glows::~Glows()
{
    glDeleteBuffers(1, &m_buffer);
    glDeleteVertexArrays(1, &m_vao);
}

void Glows::draw(const std::vector<Glow>& glows, GLuint depth) const
{
    if (glows.empty()) return;

    glBindBuffer(GL_ARRAY_BUFFER, m_buffer);
    glBufferData(GL_ARRAY_BUFFER, glows.size() * sizeof(Glow), glows.data(), GL_STREAM_DRAW);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    Uniforms::useProgram(m_program);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, depth);
    glUniform1i(Uniforms::GBuffer::GDepthTex, 0);

    glDepthMask(GL_FALSE);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA); // Light adds up, and only flames hide something
    glBindVertexArray(m_vao);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(glows.size()));
    glBindVertexArray(0);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
}
