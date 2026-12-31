/**
 * @file LocationBuilder.h
 * @brief Has Landfall make a new location in the background, and adds it to the list once it is there.
 */

#pragma once

#include "core/ChildProgram.h"
#include "environment/Locations.h"

#include <chrono>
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
    /** @param settings Says where Landfall is: landfall.json. */
    explicit LocationBuilder(Locations& locations, const std::string& settings = "landfall.json");

    /** @brief What this computer lacks, in words for the player. Empty if all is there. */
    std::string missing() const;

    /** @brief The map of the world that belongs to Landfall. */
    std::filesystem::path worldMap() const { return m_landfall / "landfall" / "web" / "world.json"; }

    /** @brief Starts, unless it is busy. Otherwise trouble() says why not. */
    bool start(const Region& region);
    void stop();

    /** @brief Reads what Landfall says. When it is done, the location joins the list. */
    void update();

    bool isBusy() const { return m_program.isRunning(); }
    const Region& region() const { return m_region; }                 ///< The last one that was started.
    const std::vector<std::string>& lines() const { return m_lines; } ///< What Landfall has said about it.
    const std::string& progress() const { return m_progress; }        ///< Of a download. Often empty.
    const std::string& trouble() const { return m_trouble; }          ///< Why it did not work, or empty.
    const std::string& finished() const { return m_finished; }        ///< Name of the location that was made last, or empty.
    std::string took() const;                                         ///< Minutes and seconds since the start.

    Locations& locations() { return m_locations; }

private:
    void finish();

    Locations&               m_locations;
    std::filesystem::path    m_landfall;  ///< Its folder.
    ChildProgram             m_program;
    Region                   m_region;
    std::vector<std::string> m_lines;
    std::string              m_progress, m_trouble, m_finished;
    bool                     m_isWritten = false; ///< Landfall says that the tiles are complete.
    std::chrono::steady_clock::time_point m_began{};
};
