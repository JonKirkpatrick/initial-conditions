/**
 * @file LandmarkBuilder.h
 * @brief Has the player's agent make a landmark in the background.
 */

#pragma once

#include "core/ChildProgram.h"
#include "environment/LandmarkShelf.h"
#include "environment/Landmarks.h"

#include <chrono>
#include <filesystem>
#include <string>
#include <vector>

/**
 * @brief Makes one landmark at a time, with tools/landmarks/maker.py. The menu holds it, so it goes on while the player does something else.
 *
 * The maker finds photos, asks the agent for a recipe, checks it, and puts what passes on the shelf by itself. So nothing is lost if
 * nobody calls update() for a while: that only reads what the maker says.
 */
class LandmarkBuilder
{
public:
    /** @param settings The file for the maker. @param maker The program. */
    explicit LandmarkBuilder(const std::string& settings = "landmark_maker.json", const std::string& maker = "../tools/landmarks/maker.py", LandmarkShelf shelf = LandmarkShelf());

    /// What is missing on this computer, and what to do about it.
    struct Missing { std::string what, how; };

    /** @brief Starts, unless it is busy. Otherwise trouble() says why not. @param region Its file. */
    bool start(const std::string& region, const Landmark& landmark);
    void stop() { m_maker.stop(); }  ///< What has passed the checks by then stays.

    /** @brief Reads what the maker says. Returns whether anything on the shelf may have changed. */
    bool update();

    bool isBusy() const { return m_maker.isRunning(); }
    const std::string& id() const { return m_id; }                     ///< Of the landmark that was started last, or empty.
    const std::string& name() const { return m_name; }                 ///< Its name.
    const std::string& trouble() const { return m_trouble; }           ///< Why it did not work, or empty.
    const std::vector<Missing>& missing() const { return m_missing; }
    bool isKept() const { return m_isKept; }                           ///< Whether one has passed the checks since it was started.
    std::string progress() const;                                      ///< What goes on, in a few words.
    std::string took() const;                                          ///< Minutes and seconds since the start.

    LandmarkShelf& shelf() { return m_shelf; }

    /** @brief Why one can't be made, or nothing if it can. */
    static std::string whyNot(const Landmark& landmark);

private:
    void hear(const std::string& line);

    std::filesystem::path m_settings, m_program;
    LandmarkShelf         m_shelf;
    ChildProgram          m_maker;
    std::string           m_id, m_name, m_trouble;
    std::vector<Missing>  m_missing;

    enum class Stage { Photos, Choosing, Thinking, Checking, Mending, Polishing } m_stage = Stage::Photos;
    bool m_isKept = false, m_hasAnswered = false;
    std::chrono::steady_clock::time_point m_began{};
};
