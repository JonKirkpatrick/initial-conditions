/**
 * @file SharedLibrary.h
 * @brief Downloads the catalogue of shared landmarks, and those that the player wants.
 */

#pragma once

#include "core/ChildProgram.h"
#include "environment/Catalogue.h"
#include "environment/LandmarkShelf.h"

#include <deque>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

/**
 * @brief The catalogue as it was last downloaded, and a copy of every landmark that somebody has looked at.
 *
 * Nothing waits: refresh(), get() and keep() begin something, and update() has to be called now and then. The menu holds it, so a
 * download goes on when the player leaves for the game, and is put in its place once they are back. Without the internet, what was downloaded before is still there. Every file is compared with what the
 * catalogue says of it, so a damaged one never gets into the game.
 */
class SharedLibrary
{
public:
    /**
     * @param settings catalogue.json: a folder of this computer to try first, for those who work on the catalogue, and where to download from.
     * @param folder For what was downloaded. Can be deleted at any time.
     */
    explicit SharedLibrary(const std::string& settings = "catalogue.json", std::filesystem::path folder = "catalogue", LandmarkShelf shelf = LandmarkShelf());

    const Catalogue& catalogue() const { return m_catalogue; }
    const std::string& picture(const SharedAsset& asset) const; ///< A small one, as the bytes of a .jpg. May be empty.

    /** @brief Gets the newest catalogue. Does nothing if this has been done since the game began, unless it went wrong. */
    void refresh();
    bool isRefreshing() const { return m_isRefreshing; }
    const std::string& trouble() const { return m_trouble; }    ///< Why the catalogue could not be had, or empty.
    const std::string& localFolder() const { return m_local; }  ///< The one on this computer that it comes from, or empty.

    /** @brief Has the files of one brought here, to look at. */
    void get(const SharedAsset& asset);

    /** @brief The same, and puts it on the shelf. @param id The landmark that it is for: its own, or that of a region where the map was drawn anew. */
    void keep(const SharedAsset& asset, const std::string& id);

    bool isGetting(const SharedAsset& asset) const;             ///< Or waiting to.
    std::size_t waiting() const { return m_wanted.size(); }     ///< How many are on their way.
    std::string whyNot(const SharedAsset& asset) const;         ///< Why the last try went wrong, or empty.
    std::filesystem::path folderOf(const SharedAsset& asset) const; ///< Its files, or an empty path if they aren't all here.

    /** @brief Returns whether anything has changed: the catalogue, what is here, or the shelf. */
    bool update();

    LandmarkShelf& shelf() { return m_shelf; }

private:
    struct Wanted
    {
        SharedAsset asset;
        std::vector<std::string> keepAs; ///< Ids on the shelf.
    };

    void load();        ///< What was downloaded before.
    void startNext();
    void want(const SharedAsset& asset, const std::string& keepAs);
    bool finish();      ///< Once the program is done.
    std::filesystem::path placeOf(const SharedAsset& asset) const;

    std::filesystem::path m_folder;
    LandmarkShelf         m_shelf;
    std::string           m_download, m_local;
    Catalogue             m_catalogue;
    std::map<std::string, std::string> m_pictures;
    std::string           m_trouble;
    std::map<std::string, std::string> m_failed; ///< Ids, and why.
    std::deque<Wanted>    m_wanted;              ///< The first is on its way, unless the catalogue is.
    ChildProgram          m_child;
    std::vector<std::string> m_lines;
    bool m_isRefreshing = false, m_wantsRefresh = false, m_isFresh = false, m_isFetching = false;
};
