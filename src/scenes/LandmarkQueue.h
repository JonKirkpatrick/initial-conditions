/**
 * @file LandmarkQueue.h
 * @brief Works through all landmarks of a region in the background: which have good photos, and then making those.
 */

#pragma once

#include "core/ChildProgram.h"
#include "environment/LandmarkShelf.h"
#include "scenes/LandmarkBuilder.h"

#include <chrono>
#include <deque>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

/**
 * @brief Has tools/landmarks/batch.py do the work, which also keeps what is known. The menu holds it, so it goes on while somebody plays.
 *
 * Whatever is stopped goes on from there the next time. Nothing is lost if nobody calls update() for a while.
 */
class LandmarkQueue
{
public:
    /** @param settings The file for the maker. @param program batch.py. @param work Where it keeps photos and what it knows, or empty for its usual place. */
    explicit LandmarkQueue(const std::string& settings = "landmark_maker.json", const std::string& program = "../tools/landmarks/batch.py", LandmarkShelf shelf = LandmarkShelf(), const std::string& work = {});

    /// What is known about one landmark.
    struct Known
    {
        std::string           state;  ///< good, fair, poor, out, skipped, failed, made or unchecked.
        std::string           why;    ///< In a few words. May be empty.
        std::optional<bool>   isToBeMade; ///< Whether it is ticked, or nothing if that can't be chosen.
        std::filesystem::path sheet;  ///< A picture with all its photos, or empty.
    };
    /// What one of them uses.
    struct Price { double dollars = 0.0, minutes = 0.0, tokens = 0.0; };

    /// @name What it can do
    /// @{
    void look(const std::string& region); ///< Finds out what is known about this one, unless it is working on another.
    void find();                          ///< Looks for photos of those that haven't been checked, and has the agent check them.
    void choose(const std::string& id, bool isToBeMade);
    void make(const std::vector<std::string>& ids); ///< One at a time, the most important first.
    void stop();
    /// @}

    /** @brief Reads what the program says. Returns whether anything that is known, or anything on the shelf, may have changed. */
    bool update();

    bool isWorking() const { return m_work.has_value(); } ///< Finding or making, not just looking.
    bool isMaking() const { return m_work == Work::Make; }
    bool isAbout(const std::string& region) const;
    std::string regionName() const { return m_region.stem().string(); }

    const Known* known(const std::string& id) const;
    std::size_t unchecked() const;                       ///< How many.
    const Price& priceOfOne() const { return m_one; }
    const Price& priceOfCheck() const { return m_check; }

    /// @name How it is coming along
    /// @{
    const std::string& id() const { return m_id; }       ///< The landmark it is busy with, or empty.
    int number() const { return m_number; }              ///< Which one of how many that is, from 1.
    int of() const { return m_of; }
    std::string progress() const;                        ///< What goes on, in a few words.
    std::string took() const;                            ///< Hours, minutes and seconds since the start.
    const std::string& paused() const { return m_paused; }   ///< Why it waits, or empty.
    const std::string& trouble() const { return m_trouble; } ///< Why it stopped, or empty.
    const std::string& result() const { return m_result; }   ///< What came out of it, once it is done.
    const std::vector<LandmarkBuilder::Missing>& missing() const { return m_missing; }
    /// @}

private:
    enum class Work { Find, Make };
    struct Job { std::vector<std::string> words; std::optional<Work> work; }; ///< What to call the program with.

    void add(Job job);
    void next();
    bool hear(const std::string& line);

    std::filesystem::path        m_settings, m_program, m_folder, m_region;
    LandmarkShelf                m_shelf;
    ChildProgram                 m_child;
    std::deque<Job>              m_jobs;  ///< Those that wait.
    std::optional<Work>          m_work;  ///< What it does or is about to do.
    std::map<std::string, Known> m_known; ///< By id.
    Price                        m_one, m_check;
    std::string                  m_id, m_step, m_paused, m_trouble, m_result;
    std::vector<LandmarkBuilder::Missing> m_missing;
    int                          m_number = 0, m_of = 0;
    bool                         m_isRunningWork = false; ///< Whether the program that runs now is the one for m_work.
    bool                         m_hasAnswered = false;
    std::chrono::steady_clock::time_point m_began{};
};
