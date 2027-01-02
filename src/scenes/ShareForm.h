/**
 * @file ShareForm.h
 * @brief What the player fills in to propose a landmark for the catalogue.
 */

#pragma once

#include "core/Browser.h"
#include "environment/Catalogue.h"
#include "environment/LandmarkLetter.h"
#include "environment/Landmarks.h"
#include "thirdparty/imgui/imgui.h"

#include <filesystem>
#include <functional>
#include <map>
#include <string>

/**
 * @brief Asks for a few words, and then opens a page of GitHub with everything filled in, where the player only has to press Create.
 *
 * So the game needs no password and no key. It is drawn into a panel of somebody else's.
 */
class ShareForm
{
public:
    /** @param settings catalogue.json, which says where to propose something. */
    explicit ShareForm(const std::string& settings = "catalogue.json");

    bool canShare() const { return !m_page.empty(); }

    /** @param folder The landmark on the shelf. @param where Its city and country, as far as anybody knows. */
    void open(const Landmark& landmark, const std::filesystem::path& folder, const std::string& where, const Catalogue& catalogue);
    bool isOpen() const { return m_isOpen; }
    void close() { m_isOpen = false; }
    void draw();

private:
    void send();

    std::string                        m_page; ///< Empty if there is none.
    std::function<void(const std::string&)> m_open = [this](const std::string& address) { m_browser.open(address); };
    std::function<void(const std::string&)> m_copy = [](const std::string& text) { ImGui::SetClipboardText(text.c_str()); };
    Browser                            m_browser;
    bool                               m_isOpen = false, m_isAgreed = false, m_isSent = false, m_isCopied = false;
    std::filesystem::path              m_folder;
    LandmarkWords                      m_words;
    std::map<std::string, std::string> m_kinds;
    std::string                        m_letter, m_trouble;
};
