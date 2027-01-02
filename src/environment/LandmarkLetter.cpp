#include "environment/LandmarkLetter.h"

#include <algorithm>
#include <cctype>
#include <format>
#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>
#include <zlib.h>

using json = nlohmann::ordered_json; // A recipe keeps its order, as some of it is read by people

namespace {

json readFrom(const std::filesystem::path& path)
{
    std::ifstream file(path);
    json data = json::parse(file, nullptr, false);
    if (data.is_discarded()) throw std::runtime_error("This landmark can't be shared, as " + path.filename().string() + " is missing or damaged.");
    return data;
}

std::string wordOf(const json& data, const char* name) { return data.contains(name) && data[name].is_string() ? data[name].get<std::string>() : std::string(); }

/// Everybody can read the page, and some photographers have put their address beside their name.
std::string withoutAddresses(const std::string& text)
{
    std::istringstream words(text);
    std::string        kept;
    for (std::string word; words >> word;)
        if (word.find('@') == std::string::npos) kept += (kept.empty() ? "" : " ") + word;
    return kept;
}

/// Without letters that mean something in an address or in Markdown.
std::string packed(const std::string& text)
{
    uLongf size = compressBound(static_cast<uLong>(text.size()));
    std::string bytes(size, '\0');
    if (compress2(reinterpret_cast<Bytef*>(bytes.data()), &size, reinterpret_cast<const Bytef*>(text.data()), static_cast<uLong>(text.size()), Z_BEST_COMPRESSION) != Z_OK)
        throw std::runtime_error("This landmark can't be packed.");
    bytes.resize(size);
    constexpr const char* LETTERS = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::string out;
    unsigned    held = 0;
    int         bits = 0;
    for (const char c : bytes)
    {
        held = (held << 8) | static_cast<unsigned char>(c);
        for (bits += 8; bits >= 6; bits -= 6) out += LETTERS[(held >> (bits - 6)) & 63];
    }
    if (bits > 0) out += LETTERS[(held << (6 - bits)) & 63];
    return out;
}

std::string forAddress(const std::string& text)
{
    std::string out;
    for (const char c : text)
    {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 128 && (std::isalnum(byte) || c == '-' || c == '_' || c == '.' || c == '~')) out += c;
        else out += std::format("%{:02X}", byte);
    }
    return out;
}

} // namespace

std::string LandmarkWords::problem() const
{
    // As tools/assets.py there allows, in letters and not bytes
    const auto check = [](const std::string& text, const char* name, std::ptrdiff_t most, bool isNeeded) -> std::string
    {
        const auto count = std::ranges::count_if(text, [](char c) { return (static_cast<unsigned char>(c) & 0xC0) != 0x80; });
        if (isNeeded && text.find_first_not_of(" \t\n") == std::string::npos) return std::format("{} is still empty.", name);
        return count > most ? std::format("{} has {} letters, and may have {}.", name, count, most) : std::string();
    };
    for (const std::string& found : { check(title, "The name", 200, true), check(also, "The other name", 200, false), check(where, "Where it is", 120, true), check(description, "The description", 400, true), check(style, "The style", 60, false) })
        if (!found.empty()) return found;
    if (tags.empty()) return "Pick at least one kind.";
    return tags.size() > 8 ? "Pick at most 8 kinds." : "";
}

std::string letterAbout(const std::filesystem::path& folder, const LandmarkWords& words)
{
    json photos = json::array();
    for (const json& photo : readFrom(folder / "photos.json"))
        if (photo.is_object() && photo.value("chosen", json(true)) == json(true))
            photos.push_back({ wordOf(photo, "title"), withoutAddresses(wordOf(photo, "by")), wordOf(photo, "licence") });
    if (photos.empty()) throw std::runtime_error("This landmark can't be shared, as nothing says which photos it was made from.");

    const json data{ { "format", 1 }, { "title", words.title }, { "also", words.also.empty() ? json::array() : json::array({ words.also }) }, { "description", words.description }, { "where", words.where },
                     { "tags", words.tags }, { "style", words.style }, { "landmark", readFrom(folder / "landmark.json") }, { "photos", photos }, { "recipe", readFrom(folder / "recipe.json") } };
    return std::format("I share **{}** in {} for everyone who plays Initial Conditions, under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).\n\n"
                       "The game wrote the part below. Leave it as it is, and press **Create**.\n\n```landmark\n{}\n```\n",
                       words.title, words.where, packed(data.dump(-1, ' ', false, json::error_handler_t::replace)));
}

std::string linkTo(const std::string& page, const std::string& title, const std::string& text) { return page + "?title=" + forAddress(title) + "&body=" + forAddress(text); }
