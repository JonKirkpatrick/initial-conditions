/**
 * @file PhotoCamera.h
 * @brief Saves what is on the screen as a picture, stamped with where it was taken.
 */

#pragma once

#include <SFML/System/Clock.hpp>
#include <SFML/System/Vector2.hpp>
#include <glm/glm.hpp>

#include <filesystem>
#include <future>
#include <string>
#include <vector>

class Renderer2D;

/**
 * @brief Takes photos into the folder `photos`, next to the level, and lists them in `photos/photos.txt`.
 */
class PhotoCamera
{
public:
    /// Where a photo is taken from, in metres.
    struct View
    {
        glm::vec3 player{};  ///< The character or the vehicle.
        glm::vec3 camera{};
        glm::vec3 forward{}; ///< Where the camera looks, with a length of 1.
    };

    /** @brief Asks for a photo of the frame that is drawn next. */
    void press() { m_isPressed = true; }

    /** @brief Call last, with everything on the screen. Takes the photo if one was asked for, and otherwise says for a moment that one was saved. */
    void update(Renderer2D& renderer, sf::Vector2u size, const View& view);

    /** @brief What is written on a photo, line by line. */
    static std::vector<std::string> stamp(const View& view);

private:
    /** @brief Writes lines on a dark band, up from the bottom left corner. */
    static void write(Renderer2D& renderer, sf::Vector2u size, const std::vector<std::string>& lines);

    /** @brief A name that no photo has yet. */
    static std::filesystem::path freshPath();

    std::future<bool> m_saving;         ///< Packing a picture takes too long for one frame.
    std::string       m_name;           ///< Of the last photo.
    sf::Clock         m_sinceSaved;
    bool              m_isPressed = false;
    bool              m_shows     = false; ///< Whether the message is still up.
    bool              m_isSaved   = false; ///< Whether saving the last one worked.
};
