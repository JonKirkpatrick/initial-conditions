/**
 * @file LocationBuilder.h
 * @brief Has Landfall make a region in the background, finds a place to start in it, and adds it to the list.
 */

#pragma once

#include "core/ChildProgram.h"
#include "core/LandfallApp.h"
#include "environment/Locations.h"

#include <atomic>
#include <chrono>
#include <future>
#include <string>
#include <vector>

/**
 * @brief Makes one location at a time. The menu holds it, so it goes on while the player does something else.
 *
 * Someone has to call update() now and then. Until then, Landfall simply goes on working.
 */
class LocationBuilder
{
public:
    /** @param settings Says where Landfall and the map of the world are: landfall.json. */
    explicit LocationBuilder(Locations& locations, const std::string& settings = "landfall.json");
    ~LocationBuilder() { stop(); }

    /** @brief The program that does the work. */
    LandfallApp& landfall() { return m_landfall; }

    /** @brief The map of the world to pick a region on. */
    const std::filesystem::path& worldMap() const { return m_worldMap; }

    /** @brief Starts, unless it is busy. Otherwise trouble() says why not. */
    bool start(const Region& region);
    void stop();

    /** @brief Reads what Landfall says. When it is done, the location joins the list. */
    void update();

    bool isBusy() const { return m_program.isRunning() || m_settling.valid(); }
    const Region& region() const { return m_region; }                 ///< The last one that was started.
    const std::vector<std::string>& lines() const { return m_lines; } ///< What Landfall has said about it.
    const std::string& progress() const { return m_progress; }        ///< Of a download. Often empty.
    const std::string& trouble() const { return m_trouble; }          ///< Why it did not work, or empty.
    const std::string& finished() const { return m_finished; }        ///< Name of the location that was made last, or empty.
    std::string took() const;                                         ///< Minutes and seconds since the start.

    Locations& locations() { return m_locations; }

private:
    void settle(); ///< Finds the start, writes the level and moves the region to the others, in a thread of its own.
    void finish();
    void tidyUp(); ///< Removes what was only needed until it is done. The cache makes it again quickly.

    Locations&               m_locations;
    LandfallApp              m_landfall;
    std::filesystem::path    m_worldMap = "world.json";
    ChildProgram             m_program;
    Region                   m_region;
    std::vector<std::string> m_lines;
    std::string              m_progress, m_trouble, m_finished;
    bool                     m_isWritten = false; ///< Landfall says that the region is complete.
    std::atomic<bool>        m_isStopped = false; ///< For that thread.
    std::future<void>        m_settling; ///< Valid while it goes on.
    std::chrono::steady_clock::time_point m_began{};
};
