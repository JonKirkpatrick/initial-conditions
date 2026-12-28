/**
 * @file Bridge.h
 * @brief Bridges: a deck to cross on, with room to pass underneath.
 */

#pragma once
#include "renderer/Model.h"

#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

/// Where a bridge goes, as a file gives it.
struct BridgeLine {
    glm::vec2 from;        ///< World X and Z of one end of the span.
    glm::vec2 to;          ///< And of the other. The way onto the land starts here.
    float     rise = 3.0f; ///< Metres that its middle is above its ends.
};

/**
 * @brief One bridge. Its deck is an arch between two banks, which may differ in height.
 */
class Bridge {
public:
    static constexpr float HALF_WIDTH = 2.3f; ///< Metres from the middle of the deck to its edge.
    static constexpr float THICKNESS  = 1.0f; ///< Metres from the top of the deck to the bottom of its girders.
    static constexpr float LANDING    = 3.0f; ///< Metres that the way onto the land goes on past either end.

    /// One model it is built from.
    struct Piece {
        std::string   model;
        ModelInstance place;
    };

    struct Deck {
        float     height;
        glm::vec3 normal;
    };

    /// @param height Returns the height of the land at a world X and Z.
    template <typename Height>
    Bridge(const BridgeLine& line, Height&& height) : Bridge(line)
    {
        // As high as the highest ground around where one gets on, so that none of it pokes through
        for (const bool isEnd : { false, true })
        {
            float& highest = isEnd ? m_end : m_start;
            highest = -1.0e9f;
            for (float past = 0.0f; past <= LANDING + 0.5f; past += 0.5f)
                for (float across = -2.0f; across <= 2.0f; across += 1.0f)
                {
                    const glm::vec2 place = (isEnd ? line.to + m_way * past : line.from - m_way * past) + m_side * across;
                    highest = glm::max(highest, height(place.x, place.y));
                }
        }
    }

    /// The deck above or below a world X and Z, if there is any.
    std::optional<Deck> deckAt(glm::vec2 place) const;

    /// Height of the deck level with a place that may be to the side of the bridge or past its ends.
    float heightBeside(glm::vec2 place) const;

    /// Metres along the bridge from its start, and to its right.
    glm::vec2 locate(glm::vec2 place) const { return { glm::dot(place - m_from, m_way), glm::dot(place - m_from, m_side) }; }

    float length() const { return m_length; }

    std::vector<Piece> pieces() const;

private:
    explicit Bridge(const BridgeLine& line);

    float     heightAt(float along) const; ///< Of the arch itself.
    float     jointAt(int number) const { return m_length * static_cast<float>(number) / static_cast<float>(m_sections); }
    glm::vec3 pointAt(float along, float across = 0.0f, float above = 0.0f) const;

    glm::vec2 m_from;
    glm::vec2 m_way;  ///< Unit direction from start to end.
    glm::vec2 m_side; ///< Unit direction to its right.
    float     m_length;
    float     m_rise;
    float     m_start = 0.0f; ///< World heights of the ends of the deck.
    float     m_end   = 0.0f;
    int       m_sections;
};

/**
 * @brief Loads where the bridges go from a JSON file.
 *
 * Entries that cannot be used are reported and skipped; the rest still load.
 */
std::vector<BridgeLine> loadBridges(const std::string& path);
