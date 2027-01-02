/**
 * @file LandmarkLetter.h
 * @brief A landmark as a text that fits into a web page, to propose it for the catalogue.
 */

#pragma once

#include <filesystem>
#include <string>
#include <vector>

/// What the player says about a landmark that they share.
struct LandmarkWords
{
    std::string title, also, description, where, style; ///< also and style may be empty.
    std::vector<std::string> tags;

    /** @brief What has to change before it can be shared, in words for the player. Empty if nothing. */
    std::string problem() const;
};

/**
 * @brief The text of an issue on GitHub: a few words to read, and the recipe, the place and the credits of the photos in a packed form.
 *
 * GitHub builds the model from that, so it isn't in there. tools/share.py of initial-conditions-assets reads it: change both together.
 * @param folder The landmark on the shelf.
 * @throws std::runtime_error if its files can't be used. The words are for the player.
 */
std::string letterAbout(const std::filesystem::path& folder, const LandmarkWords& words);

/** @brief A link that opens the page with everything filled in. May be too long for GitHub: see LONGEST_LINK. */
std::string linkTo(const std::string& page, const std::string& title, const std::string& text);

constexpr std::size_t LONGEST_LINK = 6400; ///< Bytes. GitHub refuses 7000 from those who have to sign in first.
