#include "environment/Bridge.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iostream>
#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtx/quaternion.hpp>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace {

constexpr float SECTION = 4.0f; // Metres of the deck model

// Shares of the way from the middle to the end
constexpr float TOWER = 0.583f, INNER_ANCHOR = 0.25f, OUTER_ANCHOR = 0.896f;

} // namespace

Bridge::Bridge(const BridgeLine& line)
    : m_from(line.from),
      m_way(glm::normalize(line.to - line.from)),
      m_side(-m_way.y, m_way.x),
      m_length(glm::distance(line.from, line.to)),
      m_rise(line.rise),
      m_sections(std::max(static_cast<int>(std::lround(m_length / SECTION)), 1))
{
}

float Bridge::heightAt(float along) const
{
    const float share = std::clamp(along / m_length, 0.0f, 1.0f), fromMiddle = 2.0f * share - 1.0f;
    return glm::mix(m_start, m_end, share) + m_rise * (1.0f - fromMiddle * fromMiddle);
}

float Bridge::heightBeside(glm::vec2 place) const
{
    // The sections are straight, so this is a little lower than the arch between their joints
    const float along = std::clamp(locate(place).x, 0.0f, m_length);
    const float where = along / m_length * static_cast<float>(m_sections);
    const int   first = std::min(static_cast<int>(where), m_sections - 1);
    return glm::mix(heightAt(jointAt(first)), heightAt(jointAt(first + 1)), where - static_cast<float>(first));
}

std::optional<Bridge::Deck> Bridge::deckAt(glm::vec2 place) const
{
    const glm::vec2 at = locate(place);
    if (std::abs(at.y) > HALF_WIDTH || at.x < -LANDING || at.x > m_length + LANDING) return std::nullopt;

    const bool  isLevel = at.x < 0.0f || at.x > m_length;
    const float slope   = isLevel ? 0.0f : (m_end - m_start + m_rise * 4.0f * (1.0f - 2.0f * at.x / m_length)) / m_length;
    return Deck{ heightBeside(place), glm::normalize(glm::vec3(-slope * m_way.x, 1.0f, -slope * m_way.y)) };
}

glm::vec3 Bridge::pointAt(float along, float across, float above) const
{
    const glm::vec2 place = m_from + m_way * along + m_side * across;
    return { place.x, heightBeside(place) + above, place.y };
}

std::vector<Bridge::Piece> Bridge::pieces() const
{
    // Every piece runs along its +X, with its +Z to the right
    const glm::vec3 up(0.0f, 1.0f, 0.0f);
    const glm::quat ahead = glm::angleAxis(std::atan2(-m_way.y, m_way.x), up);
    const glm::quat back  = glm::angleAxis(std::atan2(m_way.y, -m_way.x), up);

    std::vector<Piece> pieces;
    const auto add = [&](const char* model, const glm::vec3& place, const glm::quat& turned, float stretch = 1.0f, float rise = 0.0f)
    {
        pieces.push_back({ model, ModelInstance::make(place, turned, 1.0f, stretch, rise) });
    };

    for (int i = 0; i < m_sections; ++i)
    {
        const float start = jointAt(i), end = jointAt(i + 1);
        add("BridgeDeck", pointAt(start), ahead, (end - start) / SECTION, (heightAt(end) - heightAt(start)) / SECTION);
    }
    add("BridgeEnd", pointAt(0.0f), ahead);
    add("BridgeEnd", pointAt(m_length), back);

    // The rods go in pairs from the top of a tower to a drum on either side, and stick out below it
    constexpr float SADDLE = 0.28f, SADDLE_HEIGHT = 11.22f, DRUM = 2.91f, DRUM_HEIGHT = -0.40f, STICKS_OUT = 0.52f;
    const float half = m_length * 0.5f;
    for (const float way : { -1.0f, 1.0f })
    {
        const float tower = half + way * TOWER * half;
        add("BridgeTower", pointAt(tower), ahead);
        for (const auto& [share, rods] : { std::pair{ INNER_ANCHOR, 2 }, std::pair{ OUTER_ANCHOR, 4 } })
        {
            const float anchor = half + way * share * half;
            add("BridgeAnchor", pointAt(anchor), ahead);
            for (const float side : { -1.0f, 1.0f })
                for (int rod = 0; rod < rods; ++rod)
                {
                    const float apart = static_cast<float>(rod % 2) - 0.5f, above = static_cast<float>(rod / 2);
                    const glm::vec3 top    = pointAt(tower, side * SADDLE + apart * 0.17f, SADDLE_HEIGHT + above * 0.12f);
                    const glm::vec3 bottom = pointAt(anchor, side * DRUM + apart * 0.24f, DRUM_HEIGHT + above * 0.16f);
                    const float     length = glm::distance(top, bottom);
                    add("BridgeCable", top, glm::rotation(glm::vec3(1.0f, 0.0f, 0.0f), (bottom - top) / length), length + STICKS_OUT);
                }
        }
    }
    return pieces;
}

std::vector<BridgeLine> loadBridges(const std::string& path)
{
    std::vector<BridgeLine> bridges;
    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open bridge file: " << path << std::endl;
        return bridges;
    }

    try
    {
        std::size_t number = 0;
        for (const auto& entry : nlohmann::json::parse(file).at("bridges"))
        {
            ++number;
            try
            {
                for (const auto& [key, value] : entry.items())
                    if (key != "from" && key != "to" && key != "rise") throw std::runtime_error("unknown entry " + key);
                const auto place = [&](const char* name)
                {
                    const auto& point = entry.at(name);
                    if (!point.is_array() || point.size() != 2) throw std::runtime_error(std::string(name) + " must be [x, z]");
                    return glm::vec2(point[0].get<float>(), point[1].get<float>());
                };
                BridgeLine line{ .from = place("from"), .to = place("to") };
                line.rise = entry.value("rise", line.rise);

                constexpr float SHORTEST = 40.0f, STEEPEST = 0.25f; // Metres, metres it rises per metre at its ends
                const float length = glm::distance(line.from, line.to);
                if (length < SHORTEST) throw std::runtime_error("it must be at least 40 m long");
                if (line.rise < 0.0f || 4.0f * line.rise / length > STEEPEST) throw std::runtime_error("rise must be from 0 to a 16th of its length");
                bridges.push_back(line);
            }
            catch (const std::exception& e)
            {
                std::cerr << path << ": skipped bridge number " << number << ": " << e.what() << std::endl;
            }
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "Bridge file error (" << path << "): " << e.what() << std::endl;
    }
    return bridges;
}
