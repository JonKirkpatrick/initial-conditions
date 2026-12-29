/**
 * @file ConvexOutline.h
 * @brief The outline around a set of points on a plane.
 */

#pragma once
#include <algorithm>
#include <glm/glm.hpp>
#include <vector>

/// Outline seen from above around a set of points. Has fewer than 3 corners if they are in line.
inline std::vector<glm::vec2> convexOutline(std::vector<glm::vec2> points)
{
    const auto before = [](glm::vec2 a, glm::vec2 b) { return a.x != b.x ? a.x < b.x : a.y < b.y; };
    std::sort(points.begin(), points.end(), before);

    const auto turnsLeft = [](glm::vec2 a, glm::vec2 b, glm::vec2 c)
    {
        constexpr float MIN_AREA = 1e-6f; // Drops repeated corners and ones along a straight side
        return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x) > MIN_AREA;
    };

    // Andrew's monotone chain: along one side in sorted order, then back along the other
    std::vector<glm::vec2> outline;
    const auto walk = [&](auto begin, auto end)
    {
        const std::size_t start = outline.size();
        for (auto it = begin; it != end; ++it)
        {
            while (outline.size() >= start + 2
                   && !turnsLeft(outline[outline.size() - 2], outline.back(), *it)) outline.pop_back();
            outline.push_back(*it);
        }
        if (!outline.empty()) outline.pop_back(); // The other side starts with this corner
    };
    walk(points.begin(), points.end());
    walk(points.rbegin(), points.rend());
    return outline;
}
