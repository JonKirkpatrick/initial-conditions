#include <GL/glew.h>
#include "ui/PhotoCamera.h"
#include "core/Assets.h"
#include "ui/Renderer2D.h"

#include <SFML/Graphics.hpp>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <format>
#include <fstream>
#include <iostream>

namespace {

const std::filesystem::path FOLDER = "photos";
constexpr float MESSAGE_TIME = 2.5f; ///< Seconds.

} // namespace

std::vector<std::string> PhotoCamera::stamp(const View& view)
{
    const auto place = [](const glm::vec3& p) { return std::format("X {:.1f}  Y {:.1f}  Z {:.1f}", p.x, p.y, p.z); };
    return { "Player  " + place(view.player),
             "Camera  " + place(view.camera) + std::format("   Forward  {:.3f}  {:.3f}  {:.3f}", view.forward.x, view.forward.y, view.forward.z) };
}

std::filesystem::path PhotoCamera::freshPath()
{
    const std::time_t now = std::time(nullptr);
    std::tm           local{};
    localtime_r(&now, &local);
    char name[32];
    std::strftime(name, sizeof(name), "%Y-%m-%d_%H-%M-%S", &local);

    std::filesystem::path path = FOLDER / (std::string(name) + ".png");
    std::error_code       error;
    for (int i = 2; std::filesystem::exists(path, error); ++i) path = FOLDER / std::format("{}_{}.png", name, i);
    return path;
}

void PhotoCamera::write(Renderer2D& renderer, sf::Vector2u size, const std::vector<std::string>& lines)
{
    const float scale = static_cast<float>(size.y) / 1080.0f, step = 34.0f * scale;
    const float top   = static_cast<float>(size.y) - step * static_cast<float>(lines.size()) - 14.0f * scale;

    renderer.begin(size);
    sf::RectangleShape band({ static_cast<float>(size.x), static_cast<float>(size.y) - top });
    band.setPosition({ 0.0f, top });
    band.setFillColor(sf::Color(0, 0, 0, 170));
    renderer.draw(band);
    for (std::size_t i = 0; i < lines.size(); ++i)
    {
        sf::Text text(Assets::Instance().getFont("Good"), lines[i], static_cast<unsigned int>(22.0f * scale));
        text.setPosition({ 18.0f * scale, std::round(top + 8.0f * scale + step * static_cast<float>(i)) });
        text.setFillColor(sf::Color::White);
        renderer.draw(text);
    }
    renderer.end();
}

void PhotoCamera::update(Renderer2D& renderer, sf::Vector2u size, const View& view)
{
    if (m_saving.valid() && m_saving.wait_for(std::chrono::seconds(0)) == std::future_status::ready)
    {
        m_isSaved = m_saving.get();
        m_shows   = true;
        m_sinceSaved.restart();
        (m_isSaved ? std::cout : std::cerr) << (m_isSaved ? "Photo saved: " : "Cannot save the photo ") << m_name << std::endl;
    }

    if (!m_isPressed || m_saving.valid())
    {
        // One at a time: a press while the last one is being saved waits for it
        m_shows = m_shows && m_sinceSaved.getElapsedTime().asSeconds() < MESSAGE_TIME;
        if (m_shows && !m_isPressed) write(renderer, size, { (m_isSaved ? "Photo saved: " : "Cannot save the photo ") + m_name });
        return;
    }
    m_isPressed = m_shows = false;

    std::error_code error;
    std::filesystem::create_directories(FOLDER, error);
    const std::filesystem::path    path  = freshPath();
    const std::vector<std::string> lines = stamp(view);
    m_name = path.string();
    write(renderer, size, lines);

    std::vector<std::uint8_t> pixels(std::size_t{ 4 } * size.x * size.y);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, static_cast<GLsizei>(size.x), static_cast<GLsizei>(size.y), GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());

    m_saving = std::async(std::launch::async, [pixels = std::move(pixels), size, path, lines]() mutable
    {
        for (std::size_t i = 3; i < pixels.size(); i += 4) pixels[i] = 255;
        sf::Image image(size, pixels.data());
        image.flipVertically(); // OpenGL starts at the bottom
        if (!image.saveToFile(path)) return false;

        std::ofstream list(FOLDER / "photos.txt", std::ios::app);
        list << path.filename().string() << "\n";
        for (const std::string& line : lines) list << "    " << line << "\n";
        return list.good();
    });
}
