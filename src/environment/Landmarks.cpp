#include "environment/Landmarks.h"

#include "environment/RegionInfo.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <set>
#include <stdexcept>
#include <string_view>

using json = nlohmann::json;

namespace {

constexpr std::size_t MOST_BYTES = 1 << 24, MOST_LANDMARKS = 2000, MOST_POINTS = 5000, MOST_TAGS = 40;
constexpr float       TILE = 1024.0f, FURTHEST = 20000.0f; // Metres. The second is how far a shape may reach from its middle

bool isNumber(std::string_view text)
{
    return !text.empty() && text.size() <= 15 && std::ranges::all_of(text, [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; });
}

/// Ids become names of files and parts of addresses later, so they may hold nothing else.
bool isId(std::string_view id)
{
    for (const std::string_view kind : { "node/", "way/", "relation/" })
        if (id.starts_with(kind)) return isNumber(id.substr(kind.size()));
    return false;
}

Landmark::Kind kindOf(std::string_view name)
{
    using enum Landmark::Kind;
    static constexpr std::pair<std::string_view, Landmark::Kind> KINDS[] = { { "building", Building }, { "bridge", Bridge }, { "lighthouse", Lighthouse },
        { "monument", Monument }, { "castle", Castle }, { "tower", Tower }, { "artwork", Artwork } };
    const auto found = std::ranges::find(KINDS, name, [](const auto& kind) { return kind.first; });
    return found == std::end(KINDS) ? Other : found->second; // Newer regions may know more
}

glm::vec2 pointOf(const json& data, float most)
{
    const glm::vec2 point{ data.at(0).get<float>(), data.at(1).get<float>() };
    if (!(std::abs(point.x) <= most && std::abs(point.y) <= most)) throw std::runtime_error("it lies nowhere");
    return point;
}

Landmark landmarkOf(const json& data, glm::vec2 size)
{
    Landmark landmark;
    landmark.id       = data.at("id").get<std::string>();
    landmark.name     = tidyText(data.at("name").get<std::string>());
    landmark.english  = tidyText(data.value("english", ""));
    landmark.wikidata = data.value("wikidata", "");
    landmark.kind     = kindOf(data.at("kind").get<std::string>());
    landmark.at       = pointOf(data.at("at"), 1e7f);
    landmark.turned   = data.value("turned", 0.0f);
    if (!isId(landmark.id) || landmark.name.empty()) throw std::runtime_error("it has no name");
    if (!landmark.wikidata.starts_with('Q') || !isNumber(std::string_view(landmark.wikidata).substr(1))) landmark.wikidata.clear();
    if (landmark.at.x < 0.0f || landmark.at.y < 0.0f || landmark.at.x > size.x || landmark.at.y > size.y) throw std::runtime_error("it lies outside");
    if (!(std::abs(landmark.turned) <= 360.0f)) throw std::runtime_error("it is turned by no angle");

    landmark.isClosed = data.contains("outline");
    if (landmark.isClosed || data.contains("line"))
    {
        const json& points = data.at(landmark.isClosed ? "outline" : "line");
        if (!points.is_array() || points.size() < (landmark.isClosed ? 3u : 2u) || points.size() > MOST_POINTS) throw std::runtime_error("its shape is none");
        for (const json& point : points) landmark.shape.push_back(pointOf(point, FURTHEST));
    }
    if (const auto tags = data.find("tags"); tags != data.end() && tags->is_object())
        for (const auto& [key, value] : tags->items())
            if (value.is_string() && landmark.tags.size() < MOST_TAGS) landmark.tags.emplace(tidyText(key), tidyText(value.get<std::string>()));
    return landmark;
}

} // namespace

glm::vec2 Landmark::inWorld(glm::vec2 point) const
{
    const float angle = glm::radians(turned), c = std::cos(angle), s = std::sin(angle);
    return at + glm::vec2(point.x * c - point.y * s, -(point.x * s + point.y * c)); // Z grows to the south
}

std::vector<Landmark> landmarksOf(const RegionFile& region)
{
    std::vector<Landmark> landmarks;
    try
    {
        if (!region.has({ "LMRK" })) return {};
        const RegionInfo info = RegionInfo::of(region);
        const json list = json::parse(region.readText({ "LMRK" }, MOST_BYTES)).at("landmarks");
        if (!list.is_array()) return {};
        std::set<std::string> seen;
        int leftOut = 0;
        for (const json& data : list)
        {
            if (landmarks.size() == MOST_LANDMARKS) break;
            try
            {
                Landmark landmark = landmarkOf(data, TILE * glm::vec2(info.cols, info.rows));
                if (!seen.insert(landmark.id).second) throw std::runtime_error("it is there twice");
                landmarks.push_back(std::move(landmark));
            }
            catch (const std::exception&) { ++leftOut; }
        }
        if (leftOut > 0) std::cerr << region.path().string() << ": " << leftOut << " landmarks make no sense, and are left out" << std::endl;
    }
    catch (const std::exception& error) { std::cerr << region.path().string() << ": " << error.what() << std::endl; }
    return landmarks;
}

bool isLandmarkId(const std::string& id) { return isId(id); }

std::map<std::string, std::string> loadLandmarkModels(const std::string& path)
{
    std::map<std::string, std::string> models;
    std::ifstream file(path);
    const json list = json::parse(file, nullptr, false);
    if (!list.is_object())
    {
        std::cerr << path << " must hold an object with ids and models" << std::endl;
        return models;
    }
    for (const auto& [id, model] : list.items())
        if (isId(id) && model.is_string()) models.emplace(id, model.get<std::string>());
        else std::cerr << path << ": skipped " << id << std::endl;
    return models;
}
