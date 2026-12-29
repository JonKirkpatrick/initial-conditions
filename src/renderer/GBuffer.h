/**
 * @file GBuffer.h
 * @brief What each pixel shows, before it is lit.
 */

#pragma once

#include <GL/glew.h>

/**
 * @brief The textures that the world is drawn into: colour, normals, materials and depth.
 *
 * Must be created and destroyed while the window's OpenGL context is active.
 */
class GBuffer
{
public:
    GBuffer(unsigned int width, unsigned int height);
    ~GBuffer();

    GBuffer(const GBuffer&) = delete;
    GBuffer& operator=(const GBuffer&) = delete;

    /** @brief Clears it and draws into it from here on. */
    void begin() const;

    /** @brief Gives the current program all of it, in texture units 0 to 4. */
    void bind() const;

    /** @brief Changes the size that is drawn. The textures keep theirs. */
    void useSize(unsigned int width, unsigned int height) { m_gBufferWidth = width; m_gBufferHeight = height; }

    GLuint normals() const { return m_gNormalTex; }
    GLuint depth()   const { return m_gDepthTex; }
    unsigned int width()  const { return m_gBufferWidth; }
    unsigned int height() const { return m_gBufferHeight; }

private:
    /** @brief Allocates G-Buffer render textures and framebuffer attachments. */
    void initializeGBuffer(unsigned int width, unsigned int height);

    /** @brief Destroys and cleans up allocated G-Buffer textures and framebuffer. */
    void destroyGBuffer();

    GLuint              m_gBufferFBO                                = 0;    ///< Framebuffer handle for G-Buffer pass.
    GLuint              m_gAlbedoTex                                = 0;    ///< G-Buffer albedo & specular 2D render texture.
    GLuint              m_gNormalTex                                = 0;    ///< G-Buffer world normal 2D render texture.
    GLuint              m_gIndicesTex                               = 0;    ///< G-Buffer material ID / index 2D render texture.
    GLuint              m_gRetroTex                                 = 0;    ///< G-Buffer retro-reflective / custom payload texture.
    GLuint              m_gDepthTex                                 = 0;    ///< G-Buffer hardware depth attachment texture.

    unsigned int        m_gBufferWidth                              = 0;    ///< Active width dimension of G-Buffer attachments.
    unsigned int        m_gBufferHeight                             = 0;    ///< Active height dimension of G-Buffer attachments.
};
