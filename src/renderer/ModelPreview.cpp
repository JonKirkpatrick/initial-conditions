#include "renderer/ModelPreview.h"

#include "core/Assets.h"
#include "renderer/ShaderLocations.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <iostream>

namespace {

constexpr int   SAMPLES = 4, SHADOW = 2048;
constexpr float FIELD   = 0.6f;   // Radians of the picture from top to bottom
constexpr float GROUND  = 6.0f;   // Reaches of the model
constexpr float SIDEWAYS = 0.7f;  // Radians from the front to the sun, so that one sees shadows
const glm::vec3 AROUND(0.56f, 0.67f, 0.80f);

} // namespace

void ModelPreview::View::keepInside()
{
    around = std::remainder(around, glm::two_pi<float>());
    up     = std::clamp(up, 0.03f, 1.5f);
    away   = std::clamp(away, 0.25f, 2.0f);
}

void ModelPreview::Drawn::prepare()
{
    const auto at = [](std::size_t offset) { return reinterpret_cast<const void*>(offset); };
    glGenVertexArrays(1, &vao);
    glBindVertexArray(vao);
    glBindBuffer(GL_ARRAY_BUFFER, model.vertexBuffer());
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, model.indexBuffer());
    // Locations must match the target Preview in shader_locations.json
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), at(offsetof(ModelVertex, position)));
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(ModelVertex), at(offsetof(ModelVertex, normal)));
    glVertexAttribIPointer(2, 1, GL_UNSIGNED_INT, sizeof(ModelVertex), at(offsetof(ModelVertex, material)));
    for (GLuint location = 0; location <= 2; ++location) glEnableVertexAttribArray(location);
    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void ModelPreview::Drawn::draw() const
{
    const Model::IndexRange all = model.level(0);
    glBindVertexArray(vao);
    glDrawElements(GL_TRIANGLES, all.count, GL_UNSIGNED_INT, reinterpret_cast<const void*>(all.first * sizeof(std::uint32_t)));
    glBindVertexArray(0);
}

ModelPreview::ModelPreview()
    : m_program(Assets::Instance().getGLProgram("Preview"))
{
    glGenTextures(1, &m_shadow);
    glBindTexture(GL_TEXTURE_2D, m_shadow);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, SHADOW, SHADOW, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    constexpr float LIT[] = { 1.0f, 1.0f, 1.0f, 1.0f };
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, LIT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_COMPARE_REF_TO_TEXTURE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_FUNC, GL_LEQUAL);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &m_shadowFramebuffer);
    glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFramebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_shadow, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) std::cerr << "Model preview shadow FBO incomplete!" << std::endl;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

ModelPreview::~ModelPreview()
{
    for (GLuint* one : { &m_smoothFramebuffer, &m_framebuffer, &m_shadowFramebuffer }) glDeleteFramebuffers(1, one);
    for (GLuint* one : { &m_smoothColour, &m_smoothDepth }) glDeleteRenderbuffers(1, one);
    for (GLuint* one : { &m_texture, &m_shadow }) glDeleteTextures(1, one);
}

bool ModelPreview::show(const std::string& path, float front)
{
    m_front = front;
    m_model.reset();
    auto next = std::make_unique<Drawn>();
    if (!next->model.loadFromFile(path, [](const std::string& name, const MaterialData& data) { return Assets::Instance().useMaterial(name, data); })) return false;
    next->prepare();
    m_reach = std::max({ glm::length(glm::vec2(next->model.radius(), next->model.height() * 0.5f)), 1.0f });
    m_model = std::move(next);

    // A round lawn around it
    constexpr int SIDES = 64;
    const MaterialData lawn{ .albedoTint = glm::vec4(0.30f, 0.42f, 0.18f, 1.0f), .roughness = 1.0f, .specularReflectance = 0.0f };
    const auto material = static_cast<std::uint32_t>(std::max(Assets::Instance().useMaterial("PreviewLawn", lawn), 0));
    std::vector<ModelVertex>   vertices{ { glm::vec3(0.0f), { 0.0f, 1.0f, 0.0f }, material } };
    std::vector<std::uint32_t> indices;
    for (std::uint32_t i = 0; i < SIDES; ++i)
    {
        const float angle = glm::two_pi<float>() * static_cast<float>(i) / SIDES;
        vertices.push_back({ glm::vec3(std::cos(angle), 0.0f, -std::sin(angle)) * m_reach * GROUND, { 0.0f, 1.0f, 0.0f }, material });
        indices.insert(indices.end(), { 0u, 1u + i, 1u + (i + 1u) % SIDES });
    }
    m_ground = std::make_unique<Drawn>();
    m_ground->model.build(vertices, indices);
    m_ground->prepare();
    return true;
}

void ModelPreview::resize(glm::ivec2 size)
{
    m_size = size;
    if (m_texture == 0)
    {
        glGenTextures(1, &m_texture);
        glGenRenderbuffers(1, &m_smoothColour);
        glGenRenderbuffers(1, &m_smoothDepth);
        glGenFramebuffers(1, &m_framebuffer);
        glGenFramebuffers(1, &m_smoothFramebuffer);
    }
    glBindTexture(GL_TEXTURE_2D, m_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, size.x, size.y, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindRenderbuffer(GL_RENDERBUFFER, m_smoothColour);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_RGBA8, size.x, size.y);
    glBindRenderbuffer(GL_RENDERBUFFER, m_smoothDepth);
    glRenderbufferStorageMultisample(GL_RENDERBUFFER, SAMPLES, GL_DEPTH_COMPONENT24, size.x, size.y);
    glBindRenderbuffer(GL_RENDERBUFFER, 0);

    glBindFramebuffer(GL_FRAMEBUFFER, m_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_texture, 0);
    bool isComplete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, m_smoothFramebuffer);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, m_smoothColour);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_smoothDepth);
    isComplete &= glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    if (!isComplete) std::cerr << "Model preview FBO incomplete!" << std::endl;
}

void ModelPreview::render(const View& view, glm::ivec2 size)
{
    if (!m_model) return;
    size = glm::max(size, 1);
    if (size != m_size) resize(size);

    const glm::vec3 up(0.0f, 1.0f, 0.0f), middle(0.0f, m_model->model.height() * 0.42f, 0.0f), 
                    sun = glm::normalize(glm::vec3(std::sin(m_front - SIDEWAYS), 0.85f, std::cos(m_front - SIDEWAYS)));
    const float aspect   = static_cast<float>(size.x) / static_cast<float>(size.y);
    // Far enough for the upright cylinder around it, as seen from where the view begins
    const float radius   = std::max(m_model->model.radius(), 0.5f), slope = std::tan(FIELD / 2.0f), from = View{}.up;
    const float tall     = m_model->model.height() * 0.58f * std::cos(from) + radius * std::sin(from);
    const float distance = (std::max(tall / slope, radius / (slope * aspect)) + radius * 0.7f) * view.away;
    glm::vec3 eye = middle + distance * glm::vec3(std::cos(view.up) * std::sin(view.around), std::sin(view.up), std::cos(view.up) * std::cos(view.around));
    eye.y = std::max(eye.y, 0.3f);
    const glm::mat4 camera = glm::perspective(FIELD, aspect, distance * 0.02f, distance + m_reach * GROUND * 1.5f) * glm::lookAt(eye, middle, up);
    const float     half   = m_reach * 1.15f;
    const glm::mat4 light  = glm::ortho(-half, half, -half, half, -4.0f * half, 4.0f * half) * glm::lookAt(middle + sun, middle, up);

    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    Uniforms::useProgram(m_program);
    glUniform1i(Uniforms::Preview::Materials, 0);
    glUniform1i(Uniforms::Preview::Shadow, 1);
    Assets::Instance().getMaterials().bind(0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0); // It can't be read while it is drawn
    glBindFramebuffer(GL_FRAMEBUFFER, m_shadowFramebuffer);
    glViewport(0, 0, SHADOW, SHADOW);
    glClear(GL_DEPTH_BUFFER_BIT);
    glUniformMatrix4fv(Uniforms::Preview::ViewProj, 1, GL_FALSE, glm::value_ptr(light));
    m_model->draw();

    glBindFramebuffer(GL_FRAMEBUFFER, m_smoothFramebuffer);
    glViewport(0, 0, size.x, size.y);
    glClearColor(AROUND.r, AROUND.g, AROUND.b, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glBindTexture(GL_TEXTURE_2D, m_shadow);
    glUniformMatrix4fv(Uniforms::Preview::ViewProj, 1, GL_FALSE, glm::value_ptr(camera));
    glUniformMatrix4fv(Uniforms::Preview::LightViewProj, 1, GL_FALSE, glm::value_ptr(light));
    glUniform3fv(Uniforms::Preview::Eye, 1, glm::value_ptr(eye));
    glUniform3fv(Uniforms::Preview::Sun, 1, glm::value_ptr(sun));
    glUniform3fv(Uniforms::Preview::Around, 1, glm::value_ptr(AROUND));
    glUniform1f(Uniforms::Preview::Reach, m_reach * GROUND);
    m_ground->draw();
    m_model->draw();

    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_BUFFER, 0);
    glDisable(GL_DEPTH_TEST);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_smoothFramebuffer);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_framebuffer);
    glBlitFramebuffer(0, 0, size.x, size.y, 0, 0, size.x, size.y, GL_COLOR_BUFFER_BIT, GL_NEAREST);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
