#include "renderer/EyePass.h"
#include "core/Assets.h"
#include "renderer/ShaderLocations.h"

#include <cmath>
#include <glm/gtc/constants.hpp>

EyePass::EyePass()
    : m_program(Assets::Instance().getGLProgram("AnimalEye")), m_lids(MOST_SPECIES, glm::vec3(1.0f))
{
    constexpr int ROUND = 20, DOWN = 12;
    std::vector<glm::vec3>    points;
    std::vector<unsigned int> indices;
    for (int row = 0; row <= DOWN; ++row)
    {
        const float slope = glm::pi<float>() * static_cast<float>(row) / DOWN;
        for (int i = 0; i <= ROUND; ++i)
        {
            const float around = glm::two_pi<float>() * static_cast<float>(i) / ROUND;
            points.emplace_back(std::sin(slope) * std::cos(around), std::sin(slope) * std::sin(around), std::cos(slope));
            if (row == DOWN || i == ROUND) continue;
            const unsigned int a = row * (ROUND + 1) + i, b = a + ROUND + 1;
            indices.insert(indices.end(), { a, b, a + 1, a + 1, b, b + 1 });
        }
    }
    m_indexCount = static_cast<GLsizei>(indices.size());

    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glGenBuffers(1, &m_ebo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, points.size() * sizeof(glm::vec3), points.data(), GL_STATIC_DRAW);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(glm::vec3), nullptr);
    glEnableVertexAttribArray(0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, indices.size() * sizeof(unsigned int), indices.data(), GL_STATIC_DRAW);
    m_instances.attachToBoundVertexArray();
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

EyePass::~EyePass()
{
    glDeleteVertexArrays(1, &m_vao);
    glDeleteBuffers(1, &m_vbo);
    glDeleteBuffers(1, &m_ebo);
}

void EyePass::clear() { m_data.clear(); }

void EyePass::add(const Pair& pair, const glm::vec3& middle, float apart, const glm::quat& head, const CEyes& eyes)
{
    if (m_data.size() + 2 > MOST || pair.species < 0 || pair.species >= MOST_SPECIES) return;
    m_lids[pair.species] = pair.lids;
    for (const float side : { -1.0f, 1.0f })
    {
        const glm::quat faces  = head * glm::angleAxis(-side * pair.outward, glm::vec3(0.0f, 1.0f, 0.0f));
        const glm::vec3 centre = middle + head * glm::vec3(side * apart, 0.0f, 0.0f);
        m_data.push_back(EyeData{
            .centreAndSpeciesIdx = { centre, static_cast<float>(pair.species) },
            .forwardAndRadius    = { faces * glm::vec3(0.0f, 0.0f, -1.0f), side * pair.radius },
            .rightPadded         = { faces * glm::vec3(1.0f, 0.0f, 0.0f), eyes.lowerLid },
            .upPadded            = { faces * glm::vec3(0.0f, 1.0f, 0.0f), eyes.lidSlant },
            .gazeDirDilationAndEyelidClosure = { eyes.gazeDirection.x, eyes.gazeDirection.y, eyes.pupilDilation, eyes.eyelidClosure } });
    }
}

void EyePass::upload() { m_instances.update(m_data.data(), m_data.size()); }

void EyePass::draw() const
{
    if (m_instances.count() == 0) return;
    Uniforms::useProgram(m_program);
    glUniform3fv(Uniforms::AnimalEye::LidColours, MOST_SPECIES, &m_lids[0].x);
    Assets::Instance().getSpeciesUBO().bind();
    glBindVertexArray(m_vao);
    glDrawElementsInstanced(GL_TRIANGLES, m_indexCount, GL_UNSIGNED_INT, nullptr, m_instances.count());
    glBindVertexArray(0);
}
