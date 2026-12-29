/**
 * @file AmbientOcclusion.h
 * @brief Darkens corners and creases, where less of the sky reaches.
 */

#pragma once

#include <GL/glew.h>
#include <SFML/Graphics/Glsl.hpp>
#include <vector>

/**
 * @brief Works out from the normals and depths on screen how open each pixel lies (SSAO).
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class AmbientOcclusion
{
    /**
     * @brief Screen-Space Ambient Occlusion (SSAO) framebuffer and texture handle container.
     */
    struct SSAOPipeline {
        GLuint fbo = 0;      ///< Framebuffer object handle for raw SSAO pass.
        GLuint blurFBO = 0;  ///< Framebuffer object handle for SSAO blur pass.
        GLuint colorTex = 0; ///< Half-size texture storing unblurred ambient occlusion and distance.
        GLuint blurTex = 0;  ///< 2D texture storing spatially blurred ambient occlusion values.
        GLuint noiseTex = 0; ///< 4x4 tiled noise texture storing random rotation vectors.

        /**
         * @brief Destroys and cleans up OpenGL resources allocated for the SSAO pipeline.
         */
        void destroy() {
            if (fbo)     glDeleteFramebuffers(1, &fbo);
            if (blurFBO) glDeleteFramebuffers(1, &blurFBO);
            if (colorTex) glDeleteTextures(1, &colorTex);
            if (blurTex)  glDeleteTextures(1, &blurTex);
            if (noiseTex) glDeleteTextures(1, &noiseTex);
            fbo = blurFBO = colorTex = blurTex = noiseTex = 0;
        }
    };

public:
    /** @brief Makes textures for a picture of this size. */
    AmbientOcclusion(unsigned int width, unsigned int height);
    ~AmbientOcclusion();

    AmbientOcclusion(const AmbientOcclusion&) = delete;
    AmbientOcclusion& operator=(const AmbientOcclusion&) = delete;

    /** @brief Works it out for this frame. Leaves the window's framebuffer bound, and depth testing off. */
    void render(GLuint normals, GLuint depth, unsigned int width, unsigned int height, GLuint fullscreenVAO);

    /** @brief How open each pixel lies, once rendered: 1 = in the open. */
    GLuint texture() const { return m_ssaoPipeline.blurTex; }

    float m_debugSSAOKernelRadius   = 0.25f;    ///< World-space radius for SSAO sampling hemisphere.
    float m_debugSSAOBias           = 0.005f;   ///< Depth bias threshold offset preventing SSAO self-occlusion.
    int m_sampleCount               = 64;       ///< Number of kernel samples used in SSAO calculation.
    int m_ssaoKernelSize            = 64;       ///< Size of SSAO sample pattern array.

private:
    /** @brief Creates 4x4 noise texture containing random rotation vectors for SSAO. */
    void initSSAONoiseTexture();

    /** @brief Generates hemispherical sample kernel array for SSAO pass. */
    void initSSAOKernel();

    /** @brief Allocates SSAO framebuffer objects and depth-stencil texture attachments. */
    void initSSAOFramebuffers(unsigned int width, unsigned int height);

    /** @brief Executes Screen-Space Ambient Occlusion (SSAO) evaluation pass. */
    void runSSAOPass(GLuint normals, GLuint depth, unsigned int width, unsigned int height, GLuint fullscreenVAO);

    /** @brief Executes spatial bilateral blur on computed SSAO buffer. */
    void runSSAOBlurPass(GLuint normals, GLuint depth, unsigned int width, unsigned int height, GLuint fullscreenVAO);

    GLuint              m_ssao;                                     ///< Shader program for SSAO screen-space evaluation.
    GLuint              m_ssao_blur;                                ///< Shader program for SSAO spatial bilateral blur.
    SSAOPipeline        m_ssaoPipeline;                             ///< Container holding SSAO textures and framebuffers.
    std::vector<sf::Glsl::Vec3> m_ssaoKernel;                       ///< Sample kernel hemisphere vectors for SSAO.
};
