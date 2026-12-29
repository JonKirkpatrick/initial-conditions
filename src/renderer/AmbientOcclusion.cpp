#include "renderer/AmbientOcclusion.h"
#include "core/Assets.h"
#include "renderer/ShaderLocations.h"

#include <cmath>
#include <iostream>
#include <random>

AmbientOcclusion::AmbientOcclusion(unsigned int width, unsigned int height)
    : m_ssao(Assets::Instance().getGLProgram("SSAO"))
    , m_ssao_blur(Assets::Instance().getGLProgram("SSAOBlur"))
{
    initSSAONoiseTexture();
    initSSAOKernel();
    initSSAOFramebuffers(width, height);
}

AmbientOcclusion::~AmbientOcclusion()
{
    m_ssaoPipeline.destroy();
}

void AmbientOcclusion::render(GLuint normals, GLuint depth, unsigned int width, unsigned int height, GLuint fullscreenVAO)
{
    runSSAOPass(normals, depth, width, height, fullscreenVAO);
    runSSAOBlurPass(normals, depth, width, height, fullscreenVAO);
}

void AmbientOcclusion::initSSAOKernel() 
{
    std::uniform_real_distribution<float> randomFloats(0.0f, 1.0f);
    std::default_random_engine generator;

    m_ssaoKernel.clear();
    for (unsigned int i = 0; i < m_ssaoKernelSize; ++i) {
        // 1. Generate random points in a hemisphere (z goes from 0.0 to 1.0)
        sf::Glsl::Vec3 sample(
            randomFloats(generator) * 2.0f - 1.0f,
            randomFloats(generator) * 2.0f - 1.0f,
            randomFloats(generator)
        );
        
        // Normalize to push them to the edge of the hemisphere
        // (Assuming a basic normalization helper, or do it manually)
        float len = std::sqrt(sample.x * sample.x + sample.y * sample.y + sample.z * sample.z);
        if (len > 0.0f) { sample.x /= len; sample.y /= len; sample.z /= len; }

        // 2. Scale the samples so they bunch up closer to the origin 
        // This gives better close-range occlusion details
        float scale = (float)i / (float)m_ssaoKernelSize;
        // Accelerating interpolation math: lerp(0.1f, 1.0f, scale^2)
        scale = 0.1f + (scale * scale) * (1.0f - 0.1f); 
        
        sample.x *= scale;
        sample.y *= scale;
        sample.z *= scale;

        m_ssaoKernel.push_back(sample);
    }
}

void AmbientOcclusion::initSSAOFramebuffers(unsigned int width, unsigned int height) 
{
    // -------------------------------------------------------------------------
    // 1. RAW SSAO FRAMEBUFFER
    // -------------------------------------------------------------------------
    glGenFramebuffers(1, &m_ssaoPipeline.fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ssaoPipeline.fbo);

    glGenTextures(1, &m_ssaoPipeline.colorTex);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.colorTex);
    
    // Drawn at half size, as four times the pixels hardly look better once blurred
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RG16F, (width + 1) / 2, (height + 1) / 2, 0, GL_RG, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    
    // Attach texture to the FBO
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_ssaoPipeline.colorTex, 0);

    // Verify FBO is complete
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cout << "SSAO Framebuffer not complete!" << std::endl;
    }

    // -------------------------------------------------------------------------
    // 2. SSAO BLUR FRAMEBUFFER
    // -------------------------------------------------------------------------
    glGenFramebuffers(1, &m_ssaoPipeline.blurFBO);
    glBindFramebuffer(GL_FRAMEBUFFER, m_ssaoPipeline.blurFBO);

    glGenTextures(1, &m_ssaoPipeline.blurTex);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.blurTex);
    
    // The blur brings it back to full size, and only needs a single grayscale channel
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RED, width, height, 0, GL_RED, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_ssaoPipeline.blurTex, 0);

    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        std::cout << "SSAO Blur Framebuffer not complete!" << std::endl;
    }

    // Restore default framebuffer binding
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void AmbientOcclusion::initSSAONoiseTexture() 
{
    std::uniform_real_distribution<float> randomFloats(0.0f, 1.0f);
    std::default_random_engine generator;

    std::vector<sf::Glsl::Vec3> ssaoNoise;
    for (unsigned int i = 0; i < 16; ++i) {
        // Rotate around the Z-axis (z is 0.0)
        sf::Glsl::Vec3 noise(
            randomFloats(generator) * 2.0f - 1.0f,
            randomFloats(generator) * 2.0f - 1.0f,
            0.0f
        );
        ssaoNoise.push_back(noise);
    }

    // Generate the OpenGL texture
    glGenTextures(1, &m_ssaoPipeline.noiseTex);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.noiseTex);
    
    // Upload raw float data (3 channels: RGB)
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB32F, 4, 4, 0, GL_RGB, GL_FLOAT, &ssaoNoise[0].x);
    
    // CRITICAL: Set wrapping to repeat so it tiles across the full screen dimensions
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    
    glBindTexture(GL_TEXTURE_2D, 0);
}

void AmbientOcclusion::runSSAOPass(GLuint normals, GLuint depth, unsigned int width, unsigned int height, GLuint fullscreenVAO) 
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_ssaoPipeline.fbo);
    glViewport(0, 0, (width + 1) / 2, (height + 1) / 2);
    glClear(GL_COLOR_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);

    Uniforms::useProgram(m_ssao);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, normals);
    glUniform1i(Uniforms::GBuffer::GNormalTex, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, depth);
    glUniform1i(Uniforms::GBuffer::GDepthTex, 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.noiseTex);
    glUniform1i(Uniforms::SSAO::NoiseTex, 2);

    // 2. Upload Kernel & Structural Parameters
    glUniform3fv(Uniforms::SSAO::KernelSample, static_cast<GLsizei>(m_ssaoKernel.size()), &m_ssaoKernel[0].x);
    glUniform1f(Uniforms::SSAO::Radius, m_debugSSAOKernelRadius);
    glUniform1f(Uniforms::SSAO::Bias, m_debugSSAOBias);
    glUniform1i(Uniforms::SSAO::SampleCount, static_cast<GLint>(m_sampleCount));

    // 3. Procedural Screen-Space Triangle Draw Call (Zero allocation overhead)
    glBindVertexArray(fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);
    
    Uniforms::useProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void AmbientOcclusion::runSSAOBlurPass(GLuint normals, GLuint depth, unsigned int width, unsigned int height, GLuint fullscreenVAO) 
{
    glBindFramebuffer(GL_FRAMEBUFFER, m_ssaoPipeline.blurFBO);
    glViewport(0, 0, width, height);
    glClear(GL_COLOR_BUFFER_BIT);

    Uniforms::useProgram(m_ssao_blur);

    // 1. Bind Input Texture Contexts
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_ssaoPipeline.colorTex);
    glUniform1i(Uniforms::SSAOBlur::SSAOInput, 0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, normals);
    glUniform1i(Uniforms::GBuffer::GNormalTex, 1);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, depth);
    glUniform1i(Uniforms::GBuffer::GDepthTex, 2);

    // 2. Procedural Fullscreen Draw Call (Zero allocation overhead)
    glBindVertexArray(fullscreenVAO);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    Uniforms::useProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}
