#include "ui/Renderer2D.h"
#include "renderer/ShaderLocations.h"

#include <cmath>
#include <cstddef>

namespace
{
// White texels are sampled at their centre.
const sf::Vector2f kWhiteTexel(0.5f, 0.5f);

/// Unit normal of the edge p1 -> p2, pointing away from `center`.
sf::Vector2f outwardNormal(sf::Vector2f p1, sf::Vector2f p2, sf::Vector2f center)
{
    sf::Vector2f normal(p1.y - p2.y, p2.x - p1.x);
    const float length = std::sqrt(normal.x * normal.x + normal.y * normal.y);
    if (length > 0.f) { normal /= length; }
    return normal.dot(p1 - center) < 0.f ? -normal : normal;
}
}

Renderer2D::Renderer2D(GLuint program)
    : m_program(program)
{
    glGenVertexArrays(1, &m_vao);
    glGenBuffers(1, &m_vbo);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);

    const auto attribute = [](GLuint index, GLint count, GLenum type, GLboolean normalized, size_t offset) {
        glVertexAttribPointer(index, count, type, normalized, sizeof(Vertex),
                              reinterpret_cast<const void*>(offset));
        glEnableVertexAttribArray(index);
    };
    attribute(0, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, pos));
    attribute(1, 2, GL_FLOAT, GL_FALSE, offsetof(Vertex, texel));
    attribute(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, offsetof(Vertex, color));

    glBindVertexArray(0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    const unsigned char white[4] = {255, 255, 255, 255};
    glGenTextures(1, &m_whiteTexture);
    glBindTexture(GL_TEXTURE_2D, m_whiteTexture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
}

Renderer2D::~Renderer2D()
{
    glDeleteTextures(1, &m_whiteTexture);
    glDeleteBuffers(1, &m_vbo);
    glDeleteVertexArrays(1, &m_vao);
}

void Renderer2D::begin(sf::Vector2u targetSize)
{
    m_vertices.clear();
    m_currentTexture = m_whiteTexture;

    glViewport(0, 0, static_cast<GLsizei>(targetSize.x), static_cast<GLsizei>(targetSize.y));
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    Uniforms::useProgram(m_program);
    glUniform2f(Uniforms::UI::TargetSize, static_cast<float>(targetSize.x), static_cast<float>(targetSize.y));
    glUniform1i(Uniforms::UI::Tex, 0);
    glActiveTexture(GL_TEXTURE0);
}

void Renderer2D::end()
{
    flush();
    glBindTexture(GL_TEXTURE_2D, 0);
    glDisable(GL_BLEND);
    Uniforms::useProgram(0);
}

void Renderer2D::flush()
{
    if (m_vertices.empty()) { return; }

    glBindTexture(GL_TEXTURE_2D, m_currentTexture);
    glBindVertexArray(m_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_vbo);
    glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(m_vertices.size() * sizeof(Vertex)),
                 m_vertices.data(), GL_STREAM_DRAW);
    glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(m_vertices.size()));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);

    m_vertices.clear();
}

void Renderer2D::useTexture(GLuint texture)
{
    if (texture == m_currentTexture) { return; }
    flush();
    m_currentTexture = texture;
}

void Renderer2D::addQuad(const sf::Transform& transform, const sf::FloatRect& rect,
                         const sf::FloatRect& texels, sf::Color color)
{
    const auto corner = [&](float x, float y) {
        return Vertex{
            transform.transformPoint({rect.position.x + rect.size.x * x, rect.position.y + rect.size.y * y}),
            {texels.position.x + texels.size.x * x, texels.position.y + texels.size.y * y},
            color
        };
    };
    const Vertex topLeft = corner(0.f, 0.f), topRight = corner(1.f, 0.f);
    const Vertex bottomLeft = corner(0.f, 1.f), bottomRight = corner(1.f, 1.f);
    m_vertices.insert(m_vertices.end(),
                      {topLeft, bottomLeft, topRight, topRight, bottomLeft, bottomRight});
}

void Renderer2D::draw(const sf::Sprite& sprite)
{
    useTexture(sprite.getTexture().getNativeHandle());
    addQuad(sprite.getTransform(), sprite.getLocalBounds(),
            sf::FloatRect(sprite.getTextureRect()), sprite.getColor());
}

void Renderer2D::draw(const sf::Shape& shape)
{
    const size_t count = shape.getPointCount();
    if (count < 3) { return; }

    useTexture(m_whiteTexture);
    const sf::Transform& transform = shape.getTransform();
    const sf::Vector2f center = shape.getGeometricCenter();

    const auto add = [&](sf::Vector2f point, sf::Color color) {
        m_vertices.push_back({transform.transformPoint(point), kWhiteTexel, color});
    };

    for (size_t i = 0; i < count; ++i)
    {
        add(center, shape.getFillColor());
        add(shape.getPoint(i), shape.getFillColor());
        add(shape.getPoint((i + 1) % count), shape.getFillColor());
    }

    const float thickness = shape.getOutlineThickness();
    if (thickness == 0.f) { return; }

    // Push each corner out along the mitre of its two edges.
    const auto outerPoint = [&](size_t i) {
        const sf::Vector2f previous = shape.getPoint((i + count - 1) % count);
        const sf::Vector2f current  = shape.getPoint(i);
        const sf::Vector2f next     = shape.getPoint((i + 1) % count);
        const sf::Vector2f n1 = outwardNormal(previous, current, center);
        const sf::Vector2f n2 = outwardNormal(current, next, center);
        return current + (n1 + n2) / (1.f + n1.dot(n2)) * thickness;
    };

    for (size_t i = 0; i < count; ++i)
    {
        const size_t next = (i + 1) % count;
        const sf::Vector2f inner1 = shape.getPoint(i), inner2 = shape.getPoint(next);
        const sf::Vector2f outer1 = outerPoint(i),     outer2 = outerPoint(next);
        for (const sf::Vector2f& point : {inner1, outer1, inner2, inner2, outer1, outer2})
        {
            add(point, shape.getOutlineColor());
        }
    }
}

void Renderer2D::draw(const sf::Text& text)
{
    // Loading a glyph can replace the font's texture, so load every glyph before
    // asking for it.
    const sf::Font& font = text.getFont();
    const unsigned int size = text.getCharacterSize();
    const sf::String& string = text.getString();
    for (const char32_t character : string)
    {
        (void)font.getGlyph(character, size, false);
    }
    useTexture(font.getTexture(size).getNativeHandle());

    // Same spacing rules as sf::Text, so its bounds still match for centring and hit tests.
    const float spaceAdvance  = font.getGlyph(U' ', size, false).advance;
    const float letterSpacing = (spaceAdvance / 3.f) * (text.getLetterSpacing() - 1.f);

    // SFML keeps a border of empty texels around each glyph for smooth edges.
    constexpr float kPadding = 1.f;
    const sf::Vector2f padding(kPadding, kPadding);

    float x = 0.f;
    const float baseline = static_cast<float>(size);
    char32_t previous = 0;
    for (const char32_t character : string)
    {
        x += font.getKerning(previous, character, size, false);
        previous = character;

        const sf::Glyph& glyph = font.getGlyph(character, size, false);
        if (character != U' ')
        {
            const sf::FloatRect texels(glyph.textureRect);
            addQuad(text.getTransform(),
                    {sf::Vector2f(x, baseline) + glyph.bounds.position - padding, glyph.bounds.size + 2.f * padding},
                    {texels.position - padding, texels.size + 2.f * padding},
                    text.getFillColor());
        }
        x += glyph.advance + letterSpacing;
    }

    // Draw now: the caller may load more glyphs, even just by measuring the next text,
    // and that can delete the texture this text uses.
    flush();
}

void Renderer2D::drawRenderedTexture(const sf::CircleShape& circle, GLuint texture, sf::Vector2u textureSize)
{
    useTexture(texture);
    const sf::Transform& transform = circle.getTransform();
    const float diameter = circle.getRadius() * 2.f;
    const sf::Vector2f size(textureSize);

    const auto add = [&](sf::Vector2f point) {
        const sf::Vector2f texel(point.x / diameter * size.x, (1.f - point.y / diameter) * size.y);
        m_vertices.push_back({transform.transformPoint(point), texel, circle.getFillColor()});
    };

    const size_t count = circle.getPointCount();
    for (size_t i = 0; i < count; ++i)
    {
        add({circle.getRadius(), circle.getRadius()});
        add(circle.getPoint(i));
        add(circle.getPoint((i + 1) % count));
    }
}
