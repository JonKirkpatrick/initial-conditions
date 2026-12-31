/**
 * @file CritterStudio.h
 * @brief Where the player describes a critter in words, and it walks up to them.
 */

#pragma once

#include "core/ChildProgram.h"
#include "scenes/Animals.h"

#include <chrono>
#include <filesystem>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

struct ImFont;

/**
 * @brief Takes the player's words, has tools/critters/maker.py make a critter of them in the background, and brings it into the world.
 *
 * The maker asks the player's own agent for a recipe, checks it, and builds the model. Here is only what the player sees of that.
 * Critters that they keep are in a folder, and come back the next time.
 */
class CritterStudio
{
public:
    /**
     * @param animals Must outlive it.
     * @param settings The file for the maker. Critters that are kept go to a folder "critters" next to it.
     * @param maker The program, see tools/critters/maker.py.
     */
    CritterStudio(Animals& animals, const std::string& settings, const std::string& maker = "../tools/critters/maker.py");

    /** @brief Where the player is, to put critters in front of them. */
    struct View
    {
        glm::vec2 place;  ///< World X and Z.
        glm::vec2 ahead;  ///< Level.
        bool      isLand; ///< Whether the land there has loaded.
    };

    /** @brief Brings in what is ready. Call it before the animals move. */
    void update(const View& view);

    /** @brief Draws the panel at the bottom of the screen, between the engine's beginFrame() and render() of ImGui. */
    void draw(glm::vec2 screen, ImFont* font);

    /** @brief While it is open, the keyboard and the mouse are for writing. */
    bool isOpen() const { return m_isOpen; }
    void open();
    void close() { m_isOpen = false; }

    /** @brief Has a critter made, or the one that is there changed. Does nothing while another is on its way. */
    void wish(const std::string& words);

    void stop();         ///< Whatever is there already stays.
    void keep();         ///< Saves the critter, for the next time.
    void undo();         ///< Back to how it was before the last wish.
    void startAnother(); ///< The next wish is for a new critter.

    bool isBusy() const { return m_maker.isRunning(); }

private:
    /** @brief One that the player can have changed. */
    struct Critter
    {
        std::string           name;
        std::filesystem::path folder; ///< With model.glb, animal.json, species.json and recipe.json.
        bool                  isKept = false; ///< Just as it is now.
    };

    /** @brief What is missing on this computer, and what to do about it. */
    struct Missing { std::string what, how; };

    void check();
    void hear(const std::string& line);
    bool bringIn(const Critter& critter, const View& view, bool isNew);
    void bringInKept();
    void drawMissing();
    void drawWriting();
    void drawKept();
    std::string progress() const;
    std::string took() const;

    Animals&              m_animals;
    std::filesystem::path m_settings, m_program, m_keptFolder;
    ChildProgram          m_checker, m_maker;
    std::vector<std::string> m_ofTheGame; ///< Names of animals that are not for the player to change.
    std::vector<Critter>  m_kept;         ///< Those that are saved.
    bool                  m_hasBroughtKept = false;
    std::optional<Critter> m_current;     ///< The one that the next wish changes.
    std::optional<Critter> m_before;      ///< The same one before the last wish.
    std::vector<Missing>  m_missing;

    bool        m_isOpen   = false;
    bool        m_wasOpen  = false;
    std::string m_words;                  ///< In the text box.
    std::string m_wished;                 ///< What the maker works on.
    std::string m_says;                   ///< About the critter, from the agent.
    std::string m_trouble;                ///< Why it did not work.

    enum class Stage { Thinking, Mending, Checking, Polishing } m_stage = Stage::Thinking;
    int  m_problems = 0;
    bool m_hasAnswered = false; ///< The maker has said how it ended.
    View m_view{ { 0.0f, 0.0f }, { 0.0f, -1.0f }, false };
    std::chrono::steady_clock::time_point m_began;
};
