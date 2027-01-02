#include "environment/Catalogue.h"

#include "environment/Landmarks.h"
#include "environment/RegionInfo.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <iostream>
#include <nlohmann/json.hpp>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string_view>

using json = nlohmann::json;

namespace {

constexpr int         FORMAT = 1;
constexpr std::size_t MOST_ASSETS = 50000, MOST_BYTES = 5'000'000, MOST_NAMES = 20;

bool isHash(const std::string& text)
{
    return text.size() == 64 && std::ranges::all_of(text, [](char c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); });
}

bool isWikidata(const std::string& text)
{
    return text.size() > 1 && text.size() < 14 && text[0] == 'Q' && std::ranges::all_of(text.substr(1), [](char c) { return c >= '0' && c <= '9'; });
}

/// As long as tools/assets.py there allows: 400 letters of up to 4 bytes.
std::string words(const json& data, const char* name) { return tidyText(data.value(name, ""), 1600); }

SharedAsset assetOf(const json& data)
{
    SharedAsset asset;
    const json& place = data.at("place");
    asset.id = place.at("osm").get<std::string>();
    if (!isLandmarkId(asset.id)) throw std::runtime_error("it has no id");
    if (const auto page = place.find("wikidata"); page != place.end() && page->is_string() && isWikidata(page->get<std::string>())) asset.wikidata = page->get<std::string>();
    asset.version     = data.at("version").get<int>();
    asset.title       = words(data, "title");
    asset.description = words(data, "description");
    asset.where       = words(data, "where");
    asset.style       = words(data, "style");
    asset.maker       = words(data, "maker");
    asset.licence     = words(data, "licence");
    if (asset.title.find_first_not_of(' ') == std::string::npos || asset.version < 1) throw std::runtime_error("it has no title or version");
    if (const auto also = data.find("also"); also != data.end())
        for (const json& one : *also)
            if (asset.names.size() < MOST_NAMES) asset.names.push_back(words(one, "name"));
    for (const json& tag : data.at("tags"))
        if (asset.tags.size() < MOST_NAMES) asset.tags.push_back(tidyText(tag.get<std::string>()));
    const json& size = data.at("size");
    asset.size = { size.at("width").get<float>(), size.at("depth").get<float>(), size.at("height").get<float>() };
    if (!(asset.size.x > 0.0f && asset.size.y > 0.0f && asset.size.z > 0.0f && std::max({ asset.size.x, asset.size.y, asset.size.z }) < 2000.0f)) throw std::runtime_error("it has no size");

    asset.path = "landmarks/" + asset.folderName(); // The only place that it may be in
    if (data.at("path").get<std::string>() != asset.path) throw std::runtime_error("it is in an odd place");
    for (const char* name : SharedAsset::FILES)
    {
        const json& file = data.at("files").at(name);
        asset.files.push_back({ name, file.at("bytes").get<std::size_t>(), file.at("sha256").get<std::string>() });
        if (asset.files.back().bytes > MOST_BYTES || !isHash(asset.files.back().sha256)) throw std::runtime_error("its files make no sense");
    }
    return asset;
}

} // namespace

std::string SharedAsset::folderName() const
{
    std::string name = id;
    std::ranges::replace(name, '/', '-');
    return name;
}

std::string plainText(const std::string& text)
{
    // U+00C0 to U+017F without their accents. A dot stands for what has none
    static constexpr std::string_view LATIN =
        "aaaaaaaceeeeiiiidnooooo.ouuuuytsaaaaaaaceeeeiiiidnooooo.ouuuuyty"
        "aaaaaaccccccccddddeeeeeeeeeegggggggghhhhiiiiiiiiiiiijjkkklllllll"
        "lllnnnnnnnnnoooooooorrrrrrssssssssttttttuuuuuuuuuuuuwwyyyzzzzzzs";
    std::string plain;
    for (std::size_t i = 0; i < text.size(); ++i)
    {
        const auto byte = static_cast<unsigned char>(text[i]);
        if (byte >= 0xC3 && byte <= 0xC5 && i + 1 < text.size())
        {
            const std::size_t letter = (byte - 0xC3u) * 64u + (static_cast<unsigned char>(text[i + 1]) & 63u);
            if (letter < LATIN.size() && LATIN[letter] != '.')
            {
                plain += LATIN[letter];
                ++i;
                continue;
            }
        }
        plain += static_cast<char>(byte < 128 ? std::tolower(byte) : byte);
    }
    return plain;
}

Catalogue Catalogue::of(const std::string& text)
{
    const json data = json::parse(text, nullptr, false);
    if (!data.is_object() || !data.contains("format") || !data["format"].is_number_integer()) throw std::runtime_error("The catalogue can't be read.");
    if (data["format"].get<int>() > FORMAT) throw std::runtime_error("The catalogue is made for a newer version of this game. Update the game first.");
    Catalogue catalogue;
    if (!data.contains("files_at") || !data["files_at"].is_string() || !data.contains("assets") || !data["assets"].is_array()) throw std::runtime_error("The catalogue can't be read.");
    catalogue.m_filesAt = data["files_at"].get<std::string>();
    if (!catalogue.m_filesAt.ends_with('/')) catalogue.m_filesAt += '/';

    if (const auto tags = data.find("tags"); tags != data.end() && tags->is_object())
        for (const auto& [tag, meaning] : tags->items())
            if (meaning.is_string() && catalogue.m_kinds.size() < 200) catalogue.m_kinds.emplace(tidyText(tag), tidyText(meaning.get<std::string>()));

    int leftOut = 0;
    for (const json& one : data["assets"])
    {
        if (catalogue.m_all.size() == MOST_ASSETS) break;
        try
        {
            if (one.value("kind", "") != "landmark") continue; // A newer list may have more kinds
            SharedAsset asset = assetOf(one);
            if (!catalogue.m_byId.emplace(asset.id, catalogue.m_all.size()).second) throw std::runtime_error("it is there twice");
            if (!asset.wikidata.empty()) catalogue.m_byPage.emplace(asset.wikidata, catalogue.m_all.size());
            catalogue.m_all.push_back(std::move(asset));
        }
        catch (const std::exception&) { ++leftOut; }
    }
    if (leftOut > 0) std::cerr << "The catalogue: " << leftOut << " entries make no sense, and are left out" << std::endl;
    if (catalogue.m_kinds.empty()) // An older list doesn't say
        for (const std::string& tag : catalogue.tags()) catalogue.m_kinds.emplace(tag, "");
    return catalogue;
}

std::vector<std::string> Catalogue::tags() const
{
    std::set<std::string> all;
    for (const SharedAsset& asset : m_all) all.insert(asset.tags.begin(), asset.tags.end());
    return { all.begin(), all.end() };
}

std::vector<std::size_t> Catalogue::search(const std::string& wanted, const std::string& tag) const
{
    std::vector<std::string> parts;
    std::istringstream stream(plainText(wanted));
    for (std::string part; stream >> part;) parts.push_back(part);

    std::vector<std::pair<int, std::size_t>> found;
    for (std::size_t i = 0; i < m_all.size(); ++i)
    {
        const SharedAsset& asset = m_all[i];
        if (!tag.empty() && std::ranges::find(asset.tags, tag) == asset.tags.end()) continue;
        std::string names, rest = asset.description + ' ' + asset.where + ' ' + asset.style + ' ' + asset.maker;
        for (const std::string& name : asset.names) names += name + ' ';
        for (const std::string& one : asset.tags) rest += ' ' + one;
        const std::string title = plainText(asset.title);
        names = plainText(names), rest = plainText(rest);
        int score = 0;
        for (const std::string& part : parts)
        {
            const int worth = title.contains(part) ? 4 : names.contains(part) ? 2 : rest.contains(part) ? 1 : 0;
            if (worth == 0) { score = -1; break; }
            score += worth;
        }
        if (score >= 0) found.emplace_back(score, i);
    }
    std::ranges::stable_sort(found, [&](const auto& a, const auto& b)
    {
        return a.first != b.first ? a.first > b.first : plainText(m_all[a.second].title) < plainText(m_all[b.second].title);
    });
    std::vector<std::size_t> places;
    for (const auto& [score, place] : found) places.push_back(place);
    return places;
}

const SharedAsset* Catalogue::find(const Landmark& landmark) const
{
    if (const auto same = m_byId.find(landmark.id); same != m_byId.end()) return &m_all[same->second];
    const auto same = landmark.wikidata.empty() ? m_byPage.end() : m_byPage.find(landmark.wikidata);
    return same == m_byPage.end() ? nullptr : &m_all[same->second];
}

std::map<std::string, std::string> filesInZip(const std::string& zip)
{
    constexpr std::size_t HEAD = 30;
    constexpr std::uint32_t FILE = 0x04034b50;
    const auto number = [&](std::size_t at, int bytes)
    {
        std::uint32_t value = 0;
        for (int i = 0; i < bytes; ++i) value |= static_cast<std::uint32_t>(static_cast<unsigned char>(zip[at + i])) << (8 * i);
        return value;
    };
    std::map<std::string, std::string> files;
    for (std::size_t at = 0; at + HEAD <= zip.size() && number(at, 4) == FILE;)
    {
        const std::uint32_t flags = number(at + 6, 2), packing = number(at + 8, 2), packed = number(at + 18, 4), size = number(at + 22, 4);
        const std::size_t   name = number(at + 26, 2), begin = at + HEAD + name + number(at + 28, 2);
        if (packing != 0 || packed != size || (flags & 8u) != 0 || begin > zip.size() || size > zip.size() - begin) return {};
        files.emplace(zip.substr(at + HEAD, name), zip.substr(begin, size));
        at = begin + size;
    }
    return files;
}
