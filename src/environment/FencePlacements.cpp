#include "environment/FencePlacements.h"

#include <nlohmann/json.hpp>
#include <algorithm>
#include <cmath>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <map>
#include <optional>
#include <stdexcept>
#include <string_view>

namespace {

constexpr float DEGREES = 180.0f / 3.14159265f;

/// A straight stretch from one point of a fence to the next.
struct Side {
    sf::Vector2f start;
    sf::Vector2f direction; ///< Unit length.
    float        length;
    std::vector<std::pair<float, const FenceGate*>> gates; ///< With the distance from the start to each frame.

    sf::Vector2f at(float distance) const { return start + direction * distance; }
    float        yaw() const { return std::atan2(-direction.y, direction.x) * DEGREES; }
};

/// Assigns each gate to the nearest side, and moves it along to where it fits.
void placeGates(std::vector<Side>& sides, const FenceStyle& style, const FenceRun& run)
{
    for (std::size_t i = 0; i < run.gates.size(); ++i)
    {
        Side* nearest = nullptr;
        float middle = 0.0f, nearestDistance = 0.0f;
        for (Side& side : sides)
        {
            const float along    = std::clamp((run.gates[i].position - side.start).dot(side.direction), 0.0f, side.length);
            const float distance = (run.gates[i].position - side.at(along)).length();
            if (nearest && distance >= nearestDistance) continue;
            nearest = &side;
            middle = along;
            nearestDistance = distance;
        }

        const float room = nearest->length - style.gateLength;
        if (room < 0.0f)
            throw std::runtime_error("gate number " + std::to_string(i + 1) + " is wider than that side of the fence");
        nearest->gates.emplace_back(std::clamp(middle - style.gateLength * 0.5f, 0.0f, room), &run.gates[i]);
    }

    for (Side& side : sides)
    {
        std::sort(side.gates.begin(), side.gates.end());
        for (std::size_t i = 1; i < side.gates.size(); ++i)
        {
            if (side.gates[i].first < side.gates[i - 1].first + style.gateLength)
                throw std::runtime_error("two gates are in each other's way");
        }

        // A sliver of fence next to a gate would look odd, so close such gaps by moving the gate
        const float sliver = style.straightLength * 0.4f;
        float done = 0.0f;
        for (auto& [start, gate] : side.gates)
        {
            if (start - done < sliver) start = done;
            done = start + style.gateLength;
        }
        if (side.gates.empty() || side.length - done >= sliver) continue;

        // Moving the last gate to the corner must not open a new gap behind it
        float& last = side.gates.back().first;
        const float before = side.gates.size() > 1 ? side.gates[side.gates.size() - 2].first + style.gateLength : 0.0f;
        if (last > before) last = side.length - style.gateLength;
    }
}

} // namespace

PropPlacements buildFence(const FenceStyle& style, const FenceRun& run)
{
    std::vector<Side> sides;
    const std::size_t count = run.points.size();
    if (count < 2 || (run.closed && count < 3)) throw std::runtime_error("too few points");
    for (std::size_t i = 0; i + (run.closed ? 0 : 1) < count; ++i)
    {
        constexpr float SHORTEST = 0.5f; // Metres
        const sf::Vector2f offset = run.points[(i + 1) % count] - run.points[i];
        const float length = offset.length();
        if (length < SHORTEST) throw std::runtime_error("two points are in nearly the same place");
        sides.push_back({ run.points[i], offset / length, length, {} });
    }
    placeGates(sides, style, run);

    PropPlacements pieces;
    std::size_t version = 0;

    const auto addStraights = [&](const Side& side, float from, float to)
    {
        const float length = to - from;
        if (length < 0.01f) return;
        const int   number  = std::max(1, static_cast<int>(std::lround(length / style.straightLength)));
        const float each    = length / static_cast<float>(number);
        for (int i = 0; i < number; ++i)
        {
            PropPlacement piece;
            piece.position = side.at(from + each * static_cast<float>(i));
            piece.yaw      = side.yaw();
            piece.stretch  = each / style.straightLength;
            piece.footing  = PropPlacement::Footing::Slanted;
            piece.ends     = { piece.position, side.at(from + each * static_cast<float>(i + 1)) };
            piece.length   = style.straightLength;
            pieces[style.straight[version++ % style.straight.size()]].push_back(piece);
        }
    };

    for (const Side& side : sides)
    {
        float done = 0.0f;
        for (const auto& [start, gate] : side.gates)
        {
            addStraights(side, done, start);
            done = start + style.gateLength;

            PropPlacement frame;
            frame.position = side.at(start);
            frame.yaw      = side.yaw();
            frame.footing  = PropPlacement::Footing::Level;
            frame.ends     = { frame.position, side.at(done) };
            pieces[style.gateFrame].push_back(frame);

            PropPlacement leaf = frame;
            leaf.position = side.at(start + style.hinge);
            leaf.swing    = gate->open;
            leaf.footing  = PropPlacement::Footing::Hinged;
            pieces[style.gate].push_back(leaf);
        }
        addStraights(side, done, side.length);
    }

    // Posts where it turns. A straight piece's own post will do for a slight bend
    constexpr float SLIGHT = 0.985f; // Cosine of 10 degrees
    for (std::size_t i = run.closed ? 0 : 1; i < sides.size(); ++i)
    {
        const Side& before = sides[(i + sides.size() - 1) % sides.size()];
        if (before.direction.dot(sides[i].direction) > SLIGHT) continue;
        PropPlacement post;
        post.position = sides[i].start;
        post.yaw      = sides[i].yaw();
        pieces[style.corner].push_back(post);
    }
    if (!run.closed)
    {
        // Unless a gate frame already stands there
        const Side& first = sides.front();
        const Side& last  = sides.back();
        PropPlacement post;
        if (first.gates.empty() || first.gates.front().first > 0.0f)
        {
            post.position = first.start;
            post.yaw      = first.yaw() + 180.0f;
            pieces[style.end].push_back(post);
        }
        if (last.gates.empty() || last.gates.back().first + style.gateLength < last.length - 0.01f)
        {
            post.position = last.at(last.length);
            post.yaw      = last.yaw();
            pieces[style.end].push_back(post);
        }
    }
    return pieces;
}

namespace {

void checkKeys(const nlohmann::json& entry, std::initializer_list<std::string_view> known)
{
    for (const auto& [key, value] : entry.items())
    {
        if (std::find(known.begin(), known.end(), key) == known.end())
            throw std::runtime_error("unknown setting \"" + key + "\"");
    }
}

FenceStyle parseStyle(const nlohmann::json& entry)
{
    checkKeys(entry, { "straight", "corner", "end", "gateFrame", "gate", "straightLength", "gateLength", "hinge" });
    FenceStyle style;
    style.straight       = entry.at("straight").get<std::vector<std::string>>();
    style.corner         = entry.at("corner").get<std::string>();
    style.end            = entry.at("end").get<std::string>();
    style.gateFrame      = entry.at("gateFrame").get<std::string>();
    style.gate           = entry.at("gate").get<std::string>();
    style.straightLength = entry.at("straightLength").get<float>();
    style.gateLength     = entry.at("gateLength").get<float>();
    style.hinge          = entry.at("hinge").get<float>();
    if (style.straight.empty()) throw std::runtime_error("straight must name at least one model");
    if (style.straightLength <= 0.0f || style.gateLength <= 0.0f) throw std::runtime_error("lengths must be above 0");
    return style;
}

FenceRun parseRun(const nlohmann::json& entry)
{
    checkKeys(entry, { "style", "points", "closed", "gates" });
    FenceRun run;
    run.closed = entry.value("closed", false);
    for (const auto& point : entry.at("points"))
    {
        if (!point.is_array() || point.size() != 2) throw std::runtime_error("each point must be [x, z]");
        run.points.emplace_back(point[0].get<float>(), point[1].get<float>());
    }
    if (entry.contains("gates"))
    {
        for (const auto& gate : entry.at("gates"))
        {
            checkKeys(gate, { "x", "z", "open" });
            run.gates.push_back({ { gate.at("x").get<float>(), gate.at("z").get<float>() }, gate.value("open", 0.0f) });
        }
    }
    return run;
}

} // namespace

PropPlacements loadFences(const std::string& path)
{
    PropPlacements all;

    std::ifstream file(path);
    if (!file.is_open())
    {
        std::cerr << "Failed to open fence file: " << path << std::endl;
        return all;
    }

    try
    {
        const nlohmann::json j = nlohmann::json::parse(file);
        checkKeys(j, { "styles", "fences" });

        std::map<std::string, FenceStyle> styles;
        for (const auto& [name, entry] : j.at("styles").items())
        {
            try { styles[name] = parseStyle(entry); }
            catch (const std::exception& e)
            {
                std::cerr << path << ": skipped style " << name << ": " << e.what() << std::endl;
            }
        }

        std::size_t number = 0;
        for (const auto& entry : j.at("fences"))
        {
            ++number;
            try
            {
                const std::string name = entry.at("style").get<std::string>();
                const auto style = styles.find(name);
                if (style == styles.end()) throw std::runtime_error("there is no style called " + name);
                for (auto& [model, pieces] : buildFence(style->second, parseRun(entry)))
                    all[model].insert(all[model].end(), pieces.begin(), pieces.end());
            }
            catch (const std::exception& e)
            {
                std::cerr << path << ": skipped fence number " << number << ": " << e.what() << std::endl;
            }
        }
    }
    catch (const std::exception& e)
    {
        std::cerr << "Fence file error (" << path << "): " << e.what() << std::endl;
    }
    return all;
}
