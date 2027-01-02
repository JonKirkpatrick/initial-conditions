/**
 * @file Catalogue.h
 * @brief The list of models that players share: what there is, and how to find something in it.
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <map>
#include <string>
#include <unordered_map>
#include <vector>

struct Landmark;

/// A landmark that somebody has shared.
struct SharedAsset
{
    struct File { std::string name; std::size_t bytes = 0; std::string sha256; };

    static constexpr std::array FILES = { "asset.json", "recipe.json", "credits.json", "model.glb", "picture.png" };

    std::string id;       ///< In OpenStreetMap, such as way/39248805.
    std::string wikidata; ///< Such as Q4867384. May be empty.
    int         version = 1;
    std::string title, description, where, style, maker, licence;
    std::vector<std::string> names; ///< Others that it is known by.
    std::vector<std::string> tags;
    glm::vec3   size{ 0.0f };       ///< Width, depth and height in metres.
    std::string path;               ///< Of its folder, such as landmarks/way-39248805.
    std::vector<File> files;        ///< All of FILES, in that order.

    std::string folderName() const; ///< Such as way-39248805.
};

/**
 * @brief What index.json of a release of initial-conditions-assets lists.
 *
 * Whatever makes no sense is left out. Names of files and parts of addresses are only taken if they can't lead anywhere else.
 */
class Catalogue
{
public:
    Catalogue() = default;

    /** @throws std::runtime_error if it can't be read, or is made for a newer game. The words are for the player. */
    static Catalogue of(const std::string& json);

    const std::vector<SharedAsset>& all() const { return m_all; }
    const std::string& filesAt() const { return m_filesAt; } ///< Address that the paths begin from. Ends with a slash.
    std::vector<std::string> tags() const;                   ///< All that are in use, in the order of the alphabet.
    const std::map<std::string, std::string>& kinds() const { return m_kinds; } ///< All tags that one may use, and what each means.

    /**
     * @brief Places in all() of those that have every word somewhere, the best first. All of them if there are no words.
     *
     * Case and accents don't matter, so chateau finds Château. Words in the title count most, then other names.
     * @param tag Only those that have it, unless it is empty.
     */
    std::vector<std::size_t> search(const std::string& words, const std::string& tag = {}) const;

    /** @brief The one that is this landmark, by its id or else its page in Wikidata. Null if there is none. */
    const SharedAsset* find(const Landmark& landmark) const;

private:
    std::vector<SharedAsset> m_all;
    std::unordered_map<std::string, std::size_t> m_byId, m_byPage; ///< The second by Wikidata.
    std::string              m_filesAt;
    std::map<std::string, std::string> m_kinds;
};

/** @brief Small letters without accents, for comparing. */
std::string plainText(const std::string& text);

/**
 * @brief The files in a .zip that doesn't compress them, such as pictures.zip. Empty if it is anything else.
 */
std::map<std::string, std::string> filesInZip(const std::string& zip);
