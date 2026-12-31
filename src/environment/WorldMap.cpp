#include "environment/WorldMap.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <nlohmann/json.hpp>
#include <span>

// -------------------------------------------------------------------------
// The view
// -------------------------------------------------------------------------

double MapView::narrow() const
{
    const double t = std::clamp((scale / unit - 15.0) / 60.0, 0.0, 1.0);
    return 1.0 + (std::cos(glm::radians(middle.x)) - 1.0) * t * t * (3.0 - 2.0 * t);
}

glm::dvec2 MapView::toScreen(glm::dvec2 place) const
{
    return { size.x / 2.0 + (place.y - middle.y) * scale * narrow(), size.y / 2.0 - (place.x - middle.x) * scale };
}

glm::dvec2 MapView::toMap(glm::dvec2 pixel) const
{
    return { middle.x - (pixel.y - size.y / 2.0) / scale, middle.y + (pixel.x - size.x / 2.0) / scale / narrow() };
}

void MapView::keepInside()
{
    scale    = std::clamp(scale, std::min(size.x / 360.0, size.y / 180.0), 20000.0 * unit);
    middle.x = std::clamp(middle.x, -85.0, 85.0);
    middle.y = std::clamp(middle.y, -180.0, 180.0);
}

void MapView::zoom(double factor, glm::dvec2 pixel)
{
    const glm::dvec2 place = toMap(pixel);
    scale *= factor;
    keepInside();
    for (int i = 0; i < 3; ++i) middle += place - toMap(pixel); // How narrow degrees are depends on where the middle ends up
    keepInside();
}

void MapView::show(glm::dvec2 place, double degreesHigh)
{
    middle = place;
    scale  = size.y / degreesHigh;
    keepInside();
}

// -------------------------------------------------------------------------
// The world
// -------------------------------------------------------------------------

bool WorldMap::load(const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (!file.is_open()) return false;
    try
    {
        const nlohmann::json json = nlohmann::json::parse(file);
        const float steps = json.at("steps");
        const auto  read  = [&](const char* what)
        {
            std::vector<Shape> shapes;
            for (const auto& rings : json.at(what))
            {
                Shape shape{ {}, glm::vec2(std::numeric_limits<float>::max()), glm::vec2(std::numeric_limits<float>::lowest()) };
                for (const auto& numbers : rings)
                {
                    // The first point, and then the steps from one to the next
                    std::vector<glm::vec2> ring;
                    glm::ivec2 at(0);
                    for (std::size_t i = 0; i + 1 < numbers.size(); i += 2)
                    {
                        at += glm::ivec2(numbers[i].get<int>(), numbers[i + 1].get<int>());
                        ring.push_back(glm::vec2(at) / steps);
                        shape.low = glm::min(shape.low, ring.back()), shape.high = glm::max(shape.high, ring.back());
                    }
                    shape.rings.push_back(std::move(ring));
                }
                shapes.push_back(std::move(shape));
            }
            return shapes;
        };
        m_land  = read("land");
        m_lakes = read("lakes");
        m_towns.clear();
        for (const auto& town : json.at("places"))
            m_towns.push_back({ town.at(0), town.at(1), { town.at(2).get<double>(), town.at(3).get<double>() }, town.at(4).get<double>() });
        return true;
    }
    catch (const nlohmann::json::exception& error)
    {
        std::cerr << path.string() << ": " << error.what() << std::endl;
        return false;
    }
}

void WorldMap::fill(const std::vector<Shape>& shapes, const MapView& view, float sign, std::vector<float>& into)
{
    constexpr int LINES = 3; // Through each row of pixels
    const int width = static_cast<int>(view.size.x), height = static_cast<int>(view.size.y);
    std::vector<std::vector<float>> crossings(static_cast<std::size_t>(height) * LINES);

    const glm::dvec2 topLeft = view.toMap({ 0.0, 0.0 }), bottomRight = view.toMap(view.size);
    const double across = view.scale * view.narrow();
    for (const Shape& shape : shapes)
    {
        if (shape.low.x > bottomRight.y || shape.high.x < topLeft.y || shape.low.y > topLeft.x || shape.high.y < bottomRight.x) continue;
        for (const std::vector<glm::vec2>& ring : shape.rings)
        {
            const auto onScreen = [&](glm::vec2 p)
            {
                return glm::dvec2(view.size.x / 2.0 + (p.x - view.middle.y) * across, (view.size.y / 2.0 - (p.y - view.middle.x) * view.scale) * LINES);
            };
            glm::dvec2 from = onScreen(ring.back());
            for (const glm::vec2 point : ring)
            {
                const glm::dvec2 to = onScreen(point), &up = from.y < to.y ? from : to, &down = from.y < to.y ? to : from;
                // Each line goes through the middle of its part of the row
                const int first = static_cast<int>(std::ceil(std::clamp(up.y - 0.5, 0.0, height * double(LINES))));
                const int last  = static_cast<int>(std::ceil(std::clamp(down.y - 0.5, 0.0, height * double(LINES))));
                for (int line = first; line < last; ++line)
                {
                    const double x = up.x + (down.x - up.x) * (line + 0.5 - up.y) / (down.y - up.y);
                    crossings[line].push_back(static_cast<float>(std::clamp(x, 0.0, view.size.x)));
                }
                from = to;
            }
        }
    }

    // Between every other pair of crossings lies the shape. Each row holds how much changes from one pixel to the next
    #pragma omp parallel for schedule(dynamic, 16)
    for (int row = 0; row < height; ++row)
    {
        const auto lines = std::span(crossings).subspan(static_cast<std::size_t>(row) * LINES, LINES);
        if (std::ranges::all_of(lines, [](const auto& line) { return line.empty(); })) continue;
        std::vector<float> change(width + 2);
        for (int line = row * LINES; line < (row + 1) * LINES; ++line)
        {
            std::ranges::sort(crossings[line]);
            float turns = sign / LINES;
            for (const float x : crossings[line])
            {
                const int   pixel = static_cast<int>(x);
                const float part  = x - static_cast<float>(pixel);
                change[pixel] += turns * (1.0f - part), change[pixel + 1] += turns * part;
                turns = -turns;
            }
        }
        float sum = 0.0f;
        for (int x = 0; x < width; ++x) into[static_cast<std::size_t>(row) * width + x] += sum += change[x];
    }
}

std::vector<std::uint8_t> WorldMap::paint(const MapView& view) const
{
    std::vector<float> share(static_cast<std::size_t>(view.size.x) * static_cast<std::size_t>(view.size.y), 0.0f);
    fill(m_land, view, 1.0f, share);
    fill(m_lakes, view, -1.0f, share);
    std::vector<std::uint8_t> land(share.size());
    #pragma omp parallel for
    for (std::size_t i = 0; i < share.size(); ++i) land[i] = static_cast<std::uint8_t>(std::clamp(share[i], 0.0f, 1.0f) * 255.0f + 0.5f);
    return land;
}

const WorldMap::Town* WorldMap::nearestTown(glm::dvec2 place, double kilometres) const
{
    constexpr double PER_DEGREE = 111.0;
    const Town* nearest = nullptr;
    for (const Town& town : m_towns)
    {
        const glm::dvec2 way = (town.place - place) * glm::dvec2(1.0, std::cos(glm::radians(place.x))) * PER_DEGREE;
        if (const double away = glm::length(way); away < kilometres) kilometres = away, nearest = &town;
    }
    return nearest;
}

std::vector<const WorldMap::Town*> WorldMap::find(const std::string& letters, std::size_t most) const
{
    const auto lower = [](std::string text)
    {
        std::ranges::transform(text, text.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return text;
    };
    std::vector<const Town*> found, within;
    const std::string wanted = lower(letters);
    if (wanted.empty()) return found;
    for (const Town& town : m_towns)
    {
        const std::size_t at = lower(town.name).find(wanted);
        if (at == 0 && found.size() < most) found.push_back(&town);
        else if (at != 0 && at != std::string::npos) within.push_back(&town);
    }
    for (const Town* town : within)
        if (found.size() < most) found.push_back(town);
    return found;
}
