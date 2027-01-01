/**
 * @file LandfallApp.h
 * @brief Finds Landfall, the program that makes the land, and downloads it if the player wants that.
 */

#pragma once

#include "core/ChildProgram.h"

#include <filesystem>
#include <string>
#include <vector>

/**
 * @brief Where Landfall is on this computer, and whether it fits this game.
 *
 * Nothing waits: look() and fetch() begin something, and update() has to be called now and then until it is done.
 * Only fetch() uses the internet. What it gets is the game's own copy, in a folder beside the game.
 */
class LandfallApp
{
public:
    enum class State
    {
        Unknown,  ///< Nobody has looked yet.
        Looking,
        Missing,  ///< There is none that fits. trouble() may say more.
        Fetching,
        Ready,
    };

    /** @param settings landfall.json: a program to try first, and where to download from. */
    explicit LandfallApp(const std::string& settings);

    /** @brief Looks for it, unless it is known already. */
    void look();

    /** @brief Downloads the newest one. The one there was stays until the new one has shown that it works. */
    void fetch();
    void stop(); ///< Stops the download.
    void update();

    State state() const { return m_state; }
    bool isReady() const { return m_state == State::Ready; }
    bool isOwn() const;                                       ///< Whether it is the copy that the game has downloaded.
    static bool canFetch() { return !archive().empty(); }     ///< Whether there is a download for this kind of computer.
    const std::filesystem::path& program() const { return m_program; }
    const std::string& version() const { return m_version; }  ///< Such as 0.2.0. Empty until it is ready.
    const std::string& trouble() const { return m_trouble; }  ///< Why there is none, in words for the player, or empty.
    std::string progress() const;                             ///< Of the download.

private:
    static std::string archive();                                                ///< Name of the download, or empty.
    static std::filesystem::path programIn(const std::filesystem::path& folder); ///< Where it is in what was downloaded.
    void tryNext();
    void judge();    ///< After one has said its version.
    void unpacked(); ///< After a download.

    std::filesystem::path              m_own = "landfall", m_new = "landfall.new"; ///< Folders beside the game.
    std::vector<std::filesystem::path> m_places;  ///< Where it may be, the best first. The game's own copy is not among them.
    std::vector<std::filesystem::path> m_toTry;   ///< The next one last.
    std::string                        m_download;
    State                              m_state = State::Unknown;
    State                              m_before = State::Missing; ///< What to go back to if a download fails.
    std::filesystem::path              m_program, m_trying;
    std::string                        m_version, m_trouble;
    std::vector<std::string>           m_lines;
    ChildProgram                       m_child;
    bool                               m_isTryingNew = false;
};
