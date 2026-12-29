#include "renderer/GBuffer.h"
#include "renderer/ShaderLocations.h"

#include <iostream>

GBuffer::GBuffer(unsigned int width, unsigned int height)
{
    initializeGBuffer(width, height);
}

GBuffer::~GBuffer()
{
    destroyGBuffer();
}

void GBuffer::initializeGBuffer(unsigned int width, unsigned int height) 
{
    m_gBufferWidth = width;
    m_gBufferHeight = height;

    // 1. Create FBO
    glGenFramebuffers(1, &m_gBufferFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_gBufferFBO);

    // Helper lambda to create generic color textures
    auto createColorTex = [&](GLuint& tex, GLenum internalFormat, GLenum attachment) {
        glGenTextures(1, &tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, width, height, 0, GL_RGBA, 
                    (internalFormat == GL_RGBA16F ? GL_FLOAT : GL_UNSIGNED_BYTE), nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, attachment, GL_TEXTURE_2D, tex, 0);
    };

    // 2. Provision layout attachments
    createColorTex(m_gAlbedoTex,  GL_RGBA8,   GL_COLOR_ATTACHMENT0); // GB0
    createColorTex(m_gNormalTex,  GL_RGBA16F, GL_COLOR_ATTACHMENT1); // GB1
    createColorTex(m_gIndicesTex, GL_RGBA8,   GL_COLOR_ATTACHMENT2); // GB2
    createColorTex(m_gRetroTex,   GL_RGBA8,   GL_COLOR_ATTACHMENT3); // GB3

    // 3. Depth Texture (D32F)
    glGenTextures(1, &m_gDepthTex);
    glBindTexture(GL_TEXTURE_2D, m_gDepthTex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, width, height, 0, GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, m_gDepthTex, 0);

    // 4. Declare array of color buffers to draw to
    GLenum drawBuffers[] = { 
        GL_COLOR_ATTACHMENT0, 
        GL_COLOR_ATTACHMENT1, 
        GL_COLOR_ATTACHMENT2, 
        GL_COLOR_ATTACHMENT3 
    };
    glDrawBuffers(4, drawBuffers);

    // 5. Verify status
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cerr << "G-Buffer FBO incomplete! Status: 0x" << std::hex 
                << glCheckFramebufferStatus(GL_FRAMEBUFFER) << std::endl;
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void GBuffer::destroyGBuffer() 
{
    if (m_gBufferFBO) {
        glDeleteFramebuffers(1, &m_gBufferFBO);
        glDeleteTextures(1, &m_gAlbedoTex);
        glDeleteTextures(1, &m_gNormalTex);
        glDeleteTextures(1, &m_gIndicesTex);
        glDeleteTextures(1, &m_gRetroTex);
        glDeleteTextures(1, &m_gDepthTex);

        m_gBufferFBO   = 0;
        m_gAlbedoTex   = 0;
        m_gNormalTex   = 0;
        m_gIndicesTex  = 0;
        m_gRetroTex    = 0;
        m_gDepthTex    = 0;
    }
}

void GBuffer::begin() const
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_gBufferFBO);
    glViewport(0, 0, m_gBufferWidth, m_gBufferHeight);
    glClearColor(0.f, 0.f, 0.f, 0.f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);
}

void GBuffer::bind() const
{
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_gAlbedoTex);
    glUniform1i(Uniforms::GBuffer::GAlbedoTex, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, m_gNormalTex);
    glUniform1i(Uniforms::GBuffer::GNormalTex, 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_gIndicesTex);
    glUniform1i(Uniforms::GBuffer::GIndicesTex, 2);

    glActiveTexture(GL_TEXTURE3);
    glBindTexture(GL_TEXTURE_2D, m_gRetroTex);
    glUniform1i(Uniforms::GBuffer::GRetroTex, 3);

    glActiveTexture(GL_TEXTURE4);
    glBindTexture(GL_TEXTURE_2D, m_gDepthTex);
    glUniform1i(Uniforms::GBuffer::GDepthTex, 4);
}
