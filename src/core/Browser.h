/**
 * @file Browser.h
 * @brief Opens a page in the player's web browser.
 */

#pragma once

#include "core/ChildProgram.h"

#include <string>

class Browser
{
public:
    /** @brief Opens it. The browser stays open when the game ends. @param address Has to begin with https:// */
    void open(const std::string& address);

    /** @brief Why it didn't open, or empty. Known a moment later. */
    const std::string& trouble();

private:
    ChildProgram m_child;
    std::string  m_trouble;
};
