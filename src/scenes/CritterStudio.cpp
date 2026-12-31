#include "scenes/CritterStudio.h"
#include "core/Assets.h"
#include "environment/Heading.h"
#include "thirdparty/imgui/imgui.h"
#include "thirdparty/imgui/imgui_stdlib.h"
#include "ui/Theme.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <format>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>

namespace {

constexpr std::size_t MOST_WORDS = 600; // Letters, as in maker.py
constexpr std::size_t SHORTEST   = 3;

/// They get to know the player here, so they stay near and hardly run away.
constexpr float NOTICES = 2.2f, SCARES = 1.1f, SAFE = 5.0f; // Metres
constexpr float ROAMS = 7.0f, KEPT_ROAMS = 22.0f;

bool isName(const std::string& name)
{
    return name.size() >= 3 && name.size() <= 24 && std::ranges::all_of(name, [](unsigned char c) { return std::isalpha(c) != 0; });
}

std::string spaced(const std::string& name) ///< MountainGoat is for the files. The player reads Mountain Goat.
{
    std::string text;
    for (const char c : name)
    {
        if (!text.empty() && std::isupper(static_cast<unsigned char>(c))) text += ' ';
        text += c;
    }
    return text;
}

ImVec4 toImGui(const sf::Color& colour, float alpha = 1.0f) { return ImVec4(colour.r / 255.0f, colour.g / 255.0f, colour.b / 255.0f, alpha); }

} // namespace

CritterStudio::CritterStudio(Animals& animals, const std::string& settings, const std::string& maker)
    : m_animals(animals)
    , m_settings(std::filesystem::absolute(settings))
    , m_program(std::filesystem::absolute(maker))
    , m_keptFolder(m_settings.parent_path() / "critters")
{
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(m_keptFolder, error))
        if (entry.is_directory(error) && isName(entry.path().filename().string()))
            m_kept.push_back({ entry.path().filename().string(), entry.path(), true });
    std::ranges::sort(m_kept, {}, &Critter::name);
    for (const Animals::Kind& kind : animals.kinds()) m_ofTheGame.push_back(kind.name);
    check();
}

void CritterStudio::check()
{
    m_missing.clear();
    if (!std::filesystem::exists(m_program))
        m_missing.push_back({ "The critter maker", "It should be at " + m_program.string() + ", as in the game's own folder." });
    else if (!m_checker.start({ "python3", m_program.string(), "--ready", "--settings", m_settings.string() }))
        m_missing.push_back({ "Python 3", "Install it from python.org." });
}

void CritterStudio::open()
{
    m_isOpen = true;
    if (!m_missing.empty() && !m_checker.isRunning()) check();
}

// -------------------------------------------------------------------------
// Wishes
// -------------------------------------------------------------------------

void CritterStudio::wish(const std::string& words)
{
    const auto from = words.find_first_not_of(" \t\n"), to = words.find_last_not_of(" \t\n");
    if (isBusy() || from == std::string::npos || to - from + 1 < SHORTEST) return;
    m_wished = words.substr(from, std::min(to - from + 1, MOST_WORDS));
    m_trouble.clear();

    std::vector<std::string> command{ "python3", m_program.string(), "--settings", m_settings.string() };
    if (m_current) command.insert(command.end(), { "--change", (m_current->folder / "recipe.json").string() });
    std::string taken;
    for (const Animals::Kind& kind : m_animals.kinds()) taken += (taken.empty() ? "" : ",") + kind.name;
    command.insert(command.end(), { "--taken", taken });

    // Not as an argument: other people on this computer can see those
    const std::string line = nlohmann::json{ { "wish", m_wished } }.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace);
    if (!m_maker.start(command, line))
    {
        m_trouble = "Python 3 is missing.";
        return;
    }
    m_before      = m_current;
    m_hasAnswered = false;
    m_stage    = Stage::Thinking;
    m_problems = 0;
    m_began    = std::chrono::steady_clock::now();
    m_words.clear();
    m_says.clear();
}

void CritterStudio::stop()
{
    m_maker.stop();
}

void CritterStudio::startAnother()
{
    if (isBusy()) return;
    m_current.reset();
    m_before.reset();
    m_says.clear();
    m_trouble.clear();
}

void CritterStudio::keep()
{
    if (!m_current || m_current->isKept) return;
    const std::filesystem::path place = m_keptFolder / m_current->name, fresh = m_keptFolder / (m_current->name + ".new");
    try
    {
        // Never half a critter, whatever happens meanwhile
        std::filesystem::remove_all(fresh);
        std::filesystem::create_directories(fresh);
        for (const char* file : { "model.glb", "animal.json", "species.json", "recipe.json", "pictures.png" })
            std::filesystem::copy_file(m_current->folder / file, fresh / file);
        if (std::filesystem::exists(place))
        {
            const std::filesystem::path last = m_keptFolder / ("." + m_current->name + ".before");
            std::filesystem::remove_all(last);
            std::filesystem::rename(place, last);
            if (m_before && m_before->folder == place) m_before = Critter{ m_before->name, last, false };
        }
        std::filesystem::rename(fresh, place);
    }
    catch (const std::filesystem::filesystem_error& error)
    {
        m_trouble = std::string("It could not be saved: ") + error.code().message();
        std::cerr << error.what() << std::endl;
        return;
    }
    m_current->isKept = true;
    if (std::ranges::find(m_kept, m_current->name, &Critter::name) == m_kept.end()) m_kept.push_back({ m_current->name, place, true });
    std::ranges::sort(m_kept, {}, &Critter::name);
}

void CritterStudio::undo()
{
    if (isBusy() || !m_before) return;
    std::swap(m_current, m_before); // So that a second time brings the change back
    m_says = "As it was before.";
    bringIn(*m_current, m_view, false);
}

// -------------------------------------------------------------------------
// Coming into the world
// -------------------------------------------------------------------------

bool CritterStudio::bringIn(const Critter& critter, const View& view, bool isNew)
{
    if (!isName(critter.name) || std::ranges::find(m_ofTheGame, critter.name) != m_ofTheGame.end()) return false;
    std::ifstream animalFile(critter.folder / "animal.json"), speciesFile(critter.folder / "species.json");
    const nlohmann::json animal = nlohmann::json::parse(animalFile, nullptr, false), species = nlohmann::json::parse(speciesFile, nullptr, false);
    if (!animal.is_object() || !species.is_object() || animal.value("name", "") != critter.name || animal.value("model", "") != critter.name) return false;

    // One that changes stays where it is
    std::optional<std::pair<glm::vec2, glm::vec2>> was;
    for (const Animals::Resident& resident : m_animals.all())
        if (m_animals.kinds()[resident.kind].name == critter.name) was = { Heading::flat(resident.animal->position()), resident.animal->heading() };

    m_animals.remove(critter.name); // They stand on the model that is about to go
    SpeciesData eye;
    try { eye = Assets::readSpecies(species); }
    catch (const nlohmann::json::exception& error)
    {
        std::cerr << critter.name << ": " << error.what() << std::endl;
        return false;
    }
    if (!Assets::Instance().learnCritter(critter.name, (critter.folder / "model.glb").string(), eye) || !m_animals.learn(animal)) return false;

    const Animals::Kind& kind = *std::ranges::find(m_animals.kinds(), critter.name, &Animals::Kind::name);
    const glm::vec2 right(-view.ahead.y, view.ahead.x);
    const float     away  = 5.0f + 2.2f * kind.height() + kind.radius(); // All of it above the panel
    const glm::vec2 place = was ? was->first : view.place + view.ahead * away;
    const glm::vec2 faces = was ? was->second : glm::normalize(right - 0.55f * view.ahead); // From the side, and a little towards the player
    Animals::Resident* resident = m_animals.settle(critter.name, place, faces);
    if (resident == nullptr) return false;
    Animal::Habits& habits = resident->animal->habits;
    habits.notices = NOTICES + kind.radius();
    habits.scares  = SCARES + kind.radius();
    habits.safe    = SAFE + kind.radius();
    habits.roams   = isNew || was ? ROAMS : KEPT_ROAMS;
    habits.nearest  = 1.5f;
    habits.furthest = 5.0f;
    return true;
}

void CritterStudio::bringInKept()
{
    const View& view = m_view;
    // In a wide ring around the player, so that there is room in the middle for a new one
    constexpr float NEAREST = 11.0f, GOLDEN = 2.39996f; // Metres, radians
    for (std::size_t i = 0; i < m_kept.size(); ++i)
    {
        const float     turn = std::atan2(view.ahead.x, -view.ahead.y) + 0.6f + GOLDEN * static_cast<float>(i);
        const glm::vec2 way(std::sin(turn), -std::cos(turn));
        const float     away = NEAREST + 2.5f * std::sqrt(static_cast<float>(i));
        if (!bringIn(m_kept[i], { view.place + way * away, -way, true }, false)) std::cerr << "The critter " << m_kept[i].name << " could not be brought back" << std::endl;
    }
}

void CritterStudio::update(const View& view)
{
    m_view = view;
    if (view.isLand && !m_hasBroughtKept)
    {
        bringInKept();
        m_hasBroughtKept = true;
    }

    for (const std::string& line : m_checker.read()) hear(line);
    if (!isBusy()) return;
    for (const std::string& line : m_maker.read()) hear(line);
    if (!m_hasAnswered && !m_maker.isRunning()) m_trouble = "The maker stopped by itself. The terminal may say why.";
}

void CritterStudio::hear(const std::string& line)
{
    const nlohmann::json said = nlohmann::json::parse(line, nullptr, false);
    if (!said.is_object()) return;
    try
    {
        const std::string is = said.value("is", "");
        m_hasAnswered = m_hasAnswered || is == "done" || is == "failed" || is == "missing";
        if (is == "thinking")
        {
            m_problems = said.value("problems", 0);
            m_stage    = m_problems > 0 ? Stage::Mending : said.value("polishing", false) ? Stage::Polishing : Stage::Thinking;
        }
        else if (is == "checking") m_stage = Stage::Checking;
        else if (is == "ready")
        {
            const Critter critter{ said.at("name"), std::filesystem::path(said.at("folder").get<std::string>()), false };
            const bool isNew = !m_current || m_current->name != critter.name;
            if (bringIn(critter, m_view, isNew))
            {
                m_current = critter;
                m_says    = said.value("says", "");
            }
            else m_trouble = "The critter is made, but it could not come into the world. There may be no room here.";
        }
        else if (is == "done")
        {
            if (const std::string says = said.value("says", ""); !says.empty()) m_says = says;
        }
        else if (is == "failed") m_trouble = said.value("why", "It did not work.");
        else if (is == "missing")
        {
            m_missing.clear();
            for (const nlohmann::json& one : said.at("what")) m_missing.push_back({ one.at("what"), one.at("how") });
        }
    }
    catch (const nlohmann::json::exception& error) { std::cerr << "The maker said something odd: " << error.what() << std::endl; }
}

// -------------------------------------------------------------------------
// The panel
// -------------------------------------------------------------------------

std::string CritterStudio::took() const
{
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - m_began).count();
    return std::format("{}:{:02}", seconds / 60, seconds % 60);
}

std::string CritterStudio::progress() const
{
    const bool isHere = m_current && (!m_before || m_current->folder != m_before->folder);
    switch (m_stage)
    {
    case Stage::Thinking:  return m_before ? "Thinking about the change" : "Thinking about its shape";
    case Stage::Checking:  return "Building it, and seeing whether it can walk";
    case Stage::Mending:   return m_problems == 1 ? "Putting one thing right" : std::format("Putting {} things right", m_problems);
    case Stage::Polishing: return isHere ? "It's here! Looking closely for anything odd" : "Looking at it closely";
    }
    return {};
}

void CritterStudio::draw(glm::vec2 screen, ImFont* font)
{
    const float line = font->FontSize;
    ImGui::PushFont(font);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { line * 0.9f, line * 0.7f });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, line * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, line * 0.3f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, { line * 0.55f, line * 0.35f });
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, { line * 0.5f, line * 0.45f });
    ImGui::PushStyleColor(ImGuiCol_WindowBg, toImGui(Theme::color("dk-best-brown"), m_isOpen ? 0.92f : 0.72f));
    ImGui::PushStyleColor(ImGuiCol_Text, toImGui(Theme::color("sky")));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, toImGui(Theme::color("sky"), 0.55f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.35f));
    ImGui::PushStyleColor(ImGuiCol_Button, toImGui(Theme::color("best-brown")));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, toImGui(Theme::color("minor-title"), 0.55f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, toImGui(Theme::color("minor-title"), 0.8f));

    const float width = std::min(line * 44.0f, screen.x * 0.62f);
    ImGui::SetNextWindowPos({ screen.x * 0.5f, screen.y - line }, ImGuiCond_Always, { 0.5f, 1.0f });
    ImGui::SetNextWindowSize({ width, 0.0f });
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav;
    if (!m_isOpen) flags |= ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoFocusOnAppearing;
    ImGui::Begin("##CritterStudio", nullptr, flags);
    const ImVec4 highlight = toImGui(Theme::color("major-title"));

    ImGui::PushTextWrapPos(0.0f);
    if (m_current) ImGui::TextColored(highlight, "%s", spaced(m_current->name).c_str());
    else           ImGui::TextColored(highlight, "Make a critter");
    if (!m_says.empty()) ImGui::TextUnformatted(m_says.c_str());
    if (!m_trouble.empty()) ImGui::TextUnformatted(m_trouble.c_str());
    if (isBusy())
    {
        const int dots = static_cast<int>(ImGui::GetTime() * 2.0) % 4;
        ImGui::Text("%s%s", progress().c_str(), std::string(dots, '.').c_str());
        ImGui::SameLine(width - line * 3.6f);
        ImGui::TextDisabled("%s", took().c_str());
    }
    if (!m_missing.empty()) drawMissing();

    if (m_isOpen)
    {
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) close(); // Before the text box sees it, which would forget the words
        else
        {
            if (m_missing.empty()) drawWriting();
            drawKept();
        }
    }
    else if (isBusy()) ImGui::TextDisabled("Look around meanwhile. Enter opens this.");
    else ImGui::TextDisabled("%s", m_current ? "Press Enter to change it, to keep it, or to make another." : "Press Enter to describe one in your own words.");
    ImGui::PopTextWrapPos();
    m_wasOpen = m_isOpen;

    ImGui::End();
    ImGui::PopStyleColor(7);
    ImGui::PopStyleVar(6);
    ImGui::PopFont();
}

void CritterStudio::drawMissing()
{
    ImGui::TextUnformatted("Before the first one, this computer needs:");
    for (const Missing& one : m_missing)
    {
        ImGui::Bullet();
        ImGui::TextUnformatted((one.what + ". " + one.how).c_str());
    }
    if (!m_isOpen) return;
    if (m_checker.isRunning()) ImGui::TextDisabled("Looking again...");
    else if (ImGui::Button("Look again")) check();
}

void CritterStudio::drawWriting()
{
    if (isBusy())
    {
        if (ImGui::Button("Stop")) stop();
        return;
    }

    if (!m_wasOpen) ImGui::SetKeyboardFocusHere();
    const std::string hint = m_current ? "What should be different about " + spaced(m_current->name) + "?" : "A grumpy badger with a very long tail";
    const float       button = ImGui::CalcTextSize("Change it").x + 2.0f * ImGui::GetStyle().FramePadding.x;
    ImGui::SetNextItemWidth(-button - ImGui::GetStyle().ItemSpacing.x);
    bool isSent = ImGui::InputTextWithHint("##Words", hint.c_str(), &m_words, ImGuiInputTextFlags_EnterReturnsTrue);
    if (m_words.size() > MOST_WORDS)
    {
        // Not in the middle of a letter that takes several bytes
        std::size_t end = MOST_WORDS;
        while (end > 0 && (static_cast<unsigned char>(m_words[end]) & 0xC0) == 0x80) --end;
        m_words.resize(end);
    }
    ImGui::SameLine();
    isSent = ImGui::Button(m_current ? "Change it" : "Make it", { button, 0.0f }) || isSent;
    if (isSent)
    {
        wish(m_words);
        if (isBusy()) close(); // To walk about while it is made
        else ImGui::SetKeyboardFocusHere(-1);
    }

    if (!m_current) return;
    if (m_current->isKept) ImGui::TextDisabled("Kept");
    else if (ImGui::Button("Keep it")) keep();
    if (m_before)
    {
        ImGui::SameLine();
        if (ImGui::Button("Undo the change")) undo();
    }
    ImGui::SameLine();
    if (ImGui::Button("Make another")) startAnother();
}

void CritterStudio::drawKept()
{
    if (isBusy() || m_kept.empty()) return;
    ImGui::AlignTextToFramePadding();
    ImGui::TextDisabled("Kept, to change again:");
    const float edge = ImGui::GetWindowPos().x + ImGui::GetWindowContentRegionMax().x;
    for (const Critter& critter : std::vector<Critter>(m_kept))
    {
        const std::string name = spaced(critter.name);
        if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + ImGui::CalcTextSize(name.c_str()).x + 2.0f * ImGui::GetStyle().FramePadding.x < edge) ImGui::SameLine();
        if (!ImGui::Button(name.c_str())) continue;
        startAnother();
        m_current = critter;
    }
}
