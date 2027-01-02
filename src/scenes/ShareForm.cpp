#include "scenes/ShareForm.h"
#include "thirdparty/imgui/imgui.h"
#include "thirdparty/imgui/imgui_stdlib.h"
#include "ui/PanelStyle.h"
#include "ui/Theme.h"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <string_view>
#include <tuple>

namespace {

/// Kinds that follow from what the map says.
std::vector<std::string> kindsOf(const Landmark& landmark, const std::map<std::string, std::string>& known)
{
    constexpr std::tuple<const char*, const char*, const char*> RULES[] = {
        { "amenity", "place_of_worship", "church" }, { "amenity", "theatre", "culture" }, { "amenity", "townhall", "civic" }, { "amenity", "university", "education" }, { "amenity", "school", "education" },
        { "building", "cathedral", "church" }, { "building", "church", "church" }, { "building", "civic", "civic" }, { "building", "government", "civic" }, { "building", "hotel", "hotel" }, { "building", "retail", "shop" },
        { "building", "apartments", "home" }, { "building", "house", "home" }, { "building", "detached", "home" }, { "tourism", "museum", "culture" }, { "tourism", "gallery", "culture" }, { "tourism", "hotel", "hotel" },
        { "leisure", "stadium", "sport" }, { "historic", "", "historic" } };
    std::vector<std::string> kinds;
    const auto add = [&](const char* kind) { if (known.contains(kind) && !std::ranges::contains(kinds, kind)) kinds.emplace_back(kind); };
    for (const auto& [key, value, kind] : RULES)
    {
        const auto found = landmark.tags.find(key);
        if (found == landmark.tags.end() || (*value && found->second != value)) continue;
        const auto religion = landmark.tags.find("religion");
        add(std::string_view(value) == "place_of_worship" && religion != landmark.tags.end() && religion->second != "christian" ? "temple" : kind);
    }
    switch (landmark.kind)
    {
    case Landmark::Kind::Bridge:     add("bridge"); break;
    case Landmark::Kind::Lighthouse: add("lighthouse"); break;
    case Landmark::Kind::Monument:   add("monument"); break;
    case Landmark::Kind::Castle:     add("castle"); break;
    case Landmark::Kind::Tower:      add("tower"); break;
    default: break;
    }
    return kinds;
}

} // namespace

ShareForm::ShareForm(const std::string& settings)
{
    std::ifstream file(settings);
    const nlohmann::json json = nlohmann::json::parse(file, nullptr, false);
    if (json.is_object() && json.contains("share") && json["share"].is_string()) m_page = json["share"].get<std::string>();
    if (!m_page.starts_with("https://github.com/")) m_page.clear();
}

void ShareForm::open(const Landmark& landmark, const std::filesystem::path& folder, const std::string& where, const Catalogue& catalogue)
{
    m_isOpen   = true;
    m_isAgreed = m_isSent = m_isCopied = false;
    m_folder   = folder;
    m_kinds    = catalogue.kinds();
    m_trouble.clear();
    m_words = { .title = landmark.english.empty() ? landmark.name : landmark.english, .also = landmark.english.empty() ? "" : landmark.name, .description = {}, .where = where, .style = {}, .tags = kindsOf(landmark, m_kinds) };
    if (const SharedAsset* known = catalogue.find(landmark)) // Somebody has described it already
        m_words = { .title = known->title, .also = known->names.empty() ? "" : known->names.front(), .description = known->description, .where = known->where, .style = known->style, .tags = known->tags };
}

void ShareForm::send()
{
    try { m_letter = letterAbout(m_folder, m_words); }
    catch (const std::exception& error) { m_trouble = error.what(); return; }
    const std::string title = "Share " + m_words.title;
    std::string       link  = linkTo(m_page, title, m_letter);
    m_isCopied = link.size() > LONGEST_LINK;
    if (m_isCopied)
    {
        m_copy(m_letter);
        link = linkTo(m_page, title, "");
    }
    m_open(link);
    m_isSent = true;
}

void ShareForm::draw()
{
    ImGui::TextColored(PanelStyle::toImGui(Theme::color("major-title")), "Share %s", m_words.title.c_str());
    if (m_isSent)
    {
        if (const std::string& trouble = m_browser.trouble(); !trouble.empty()) ImGui::TextUnformatted(trouble.c_str());
        else if (m_isCopied) ImGui::TextUnformatted("This one is too large for a link, so it has been copied. Your browser has a page of GitHub: paste it into the large field there, and press Create.");
        else ImGui::TextUnformatted("Your browser has a page of GitHub with everything filled in. Press Create there.");
        ImGui::TextDisabled("%s", "You need an account there. It is then built and checked, and you get an answer on that page. Once it is approved, everyone can have it.");
        ImGui::Spacing();
        if (ImGui::Button("Open the page again")) send();
        if (!m_isCopied)
        {
            ImGui::TextDisabled("%s", "If the page doesn't show it, copy it from here, and paste it there.");
            if (ImGui::Button("Copy it")) m_copy(m_letter);
        }
        ImGui::Spacing();
        if (ImGui::Button("Done")) close();
        return;
    }

    const auto field = [](const char* label, const char* hint, std::string& text)
    {
        ImGui::TextDisabled("%s", label);
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::InputTextWithHint((std::string("##") + label).c_str(), hint, &text);
    };
    field("Its name", "", m_words.title);
    field("Another name for it, if it has one", "Such as one in another language", m_words.also);
    field("City, region and country", "Victoria, British Columbia, Canada", m_words.where);
    field("What it is, and what one notices about it", "A red brick hotel with steep roofs", m_words.description);
    if (ImGui::CalcTextSize(m_words.description.c_str()).x > ImGui::GetContentRegionAvail().x) ImGui::TextUnformatted(m_words.description.c_str()); // The field only shows a part
    field("Style, if it has one", "Gothic Revival", m_words.style);

    ImGui::TextDisabled("%s", "Of which kinds is it?");
    const float right = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x, gap = ImGui::GetStyle().ItemSpacing.x * 0.6f;
    bool isFirst = true;
    for (const auto& [kind, meaning] : m_kinds)
    {
        const float wide = ImGui::CalcTextSize(kind.c_str()).x + ImGui::GetStyle().FramePadding.x * 2.0f;
        if (!isFirst)
        {
            ImGui::SameLine(0.0f, gap);
            if (ImGui::GetCursorPosX() + wide > right) ImGui::NewLine();
        }
        isFirst = false;
        const auto found = std::ranges::find(m_words.tags, kind);
        const bool isIn  = found != m_words.tags.end();
        if (isIn) ImGui::PushStyleColor(ImGuiCol_Button, IM_COL32(46, 110, 72, 255));
        if (ImGui::Button(kind.c_str()))
        {
            if (isIn) m_words.tags.erase(found);
            else m_words.tags.push_back(kind);
        }
        if (isIn) ImGui::PopStyleColor();
        if (!meaning.empty()) ImGui::SetItemTooltip("%s", meaning.c_str());
    }

    ImGui::Spacing();
    ImGui::Checkbox("##Agreed", &m_isAgreed);
    ImGui::SameLine();
    ImGui::TextUnformatted("Everyone may use and change it under CC BY-SA 4.0, and it names my account on GitHub as its maker");
    const std::string problem = m_words.problem();
    if (!m_trouble.empty()) ImGui::TextUnformatted(m_trouble.c_str());
    else if (!problem.empty()) ImGui::TextDisabled("%s", problem.c_str());
    ImGui::BeginDisabled(!problem.empty() || !m_isAgreed);
    if (ImGui::Button("Share")) send();
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("Never mind")) close();
}
