/**
 * @file ChildProgram.h
 * @brief Another program that works in the background while the game goes on.
 */

#pragma once

#include <string>
#include <sys/types.h>
#include <vector>

/**
 * @brief Starts a program, gives it one line to read, and collects the lines that it writes, without ever waiting for it.
 *
 * It never goes through a shell, so nothing in the arguments or the line can be taken for a command. The program can tell
 * that the game is gone by the end of its input. Whatever it starts itself is stopped along with it.
 */
class ChildProgram
{
public:
    ChildProgram() = default;
    ~ChildProgram() { stop(); }

    ChildProgram(const ChildProgram&) = delete;
    ChildProgram& operator=(const ChildProgram&) = delete;

    /**
     * @brief Starts it, after stopping what ran before.
     * @param arguments The program, which is looked for in PATH, and what it gets to know.
     * @param line For its input. At most a few thousand letters.
     * @return `false` if there is no such program.
     */
    bool start(const std::vector<std::string>& arguments, const std::string& line = {});

    /** @brief The whole lines that it has written since the last time. */
    std::vector<std::string> read();

    /** @brief Whether it still runs or has written something that nobody has read yet. */
    bool isRunning() const { return m_id > 0; }

    /** @brief Stops it and all that it has started. */
    void stop();

private:
    void closePipes();

    pid_t       m_id = 0;      ///< Also the group of everything that it starts.
    int         m_input = -1;  ///< To the program.
    int         m_output = -1; ///< From it.
    std::string m_unfinished;  ///< Of a line.
};
