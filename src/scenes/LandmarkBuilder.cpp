#include "scenes/LandmarkBuilder.h"

#include <format>
#include <iostream>
#include <nlohmann/json.hpp>

LandmarkBuilder::LandmarkBuilder(const std::string& settings, const std::string& maker, LandmarkShelf shelf)
    : m_settings(std::filesystem::absolute(settings))
    , m_program(std::filesystem::absolute(maker))
    , m_shelf(std::move(shelf))
{}

std::string LandmarkBuilder::whyNot(const Landmark& landmark)
{
    constexpr float LARGEST = 390.0f; // Metres from the middle, as in describe.py
    if (landmark.kind == Landmark::Kind::Bridge) return "Bridges can't be made yet.";
    if (!landmark.isClosed) return "The map doesn't have its outline, so it can't be made yet.";
    for (const glm::vec2 point : landmark.shape)
        if (std::max(std::abs(point.x), std::abs(point.y)) > LARGEST) return "It is too large to be made.";
    return {};
}

bool LandmarkBuilder::start(const std::string& region, const Landmark& landmark)
{
    if (isBusy()) return false;
    m_id      = landmark.id;
    m_name    = landmark.name;
    m_trouble = whyNot(landmark);
    m_missing.clear();
    m_isKept = m_hasAnswered = false;
    m_stage  = Stage::Photos;
    m_began  = std::chrono::steady_clock::now();
    if (m_trouble.empty() && !std::filesystem::exists(m_program)) m_trouble = "The maker of landmarks is missing. It should be at " + m_program.string() + ".";
    if (!m_trouble.empty()) return false;

    if (!m_maker.start({ "python3", m_program.string(), "--region", std::filesystem::absolute(region).string(), "--landmark", landmark.id,
                         "--keep", std::filesystem::absolute(m_shelf.folder()).string(), "--settings", m_settings.string() }, "go"))
    {
        m_trouble = "Python 3 is missing. Install it from python.org.";
        return false;
    }
    return true;
}

bool LandmarkBuilder::update()
{
    if (!isBusy()) return false;
    const bool wasKept = std::exchange(m_isKept, false);
    for (const std::string& line : m_maker.read()) hear(line);
    const bool isNew = m_isKept;
    m_isKept |= wasKept;
    if (!m_hasAnswered && !m_maker.isRunning()) m_trouble = "The maker stopped by itself. The terminal may say why.";
    return isNew;
}

void LandmarkBuilder::hear(const std::string& line)
{
    const nlohmann::json said = nlohmann::json::parse(line, nullptr, false);
    if (!said.is_object()) return;
    try
    {
        const std::string is = said.value("is", "");
        m_hasAnswered = m_hasAnswered || is == "done" || is == "failed" || is == "missing";
        if (is == "photos") m_stage = Stage::Photos;
        else if (is == "choosing") m_stage = Stage::Choosing;
        else if (is == "checking") m_stage = Stage::Checking;
        else if (is == "thinking") m_stage = said.value("polishing", false) ? Stage::Polishing : said.value("mending", false) ? Stage::Mending : Stage::Thinking;
        else if (is == "kept") m_isKept = true;
        else if (is == "failed") m_trouble = said.value("why", "It did not work.");
        else if (is == "missing")
            for (const nlohmann::json& one : said.at("what")) m_missing.push_back({ one.at("what"), one.at("how") });
    }
    catch (const nlohmann::json::exception& error) { std::cerr << "The maker said something odd: " << error.what() << std::endl; }
}

std::string LandmarkBuilder::progress() const
{
    switch (m_stage)
    {
    case Stage::Photos:    return "Looking for photos of it";
    case Stage::Choosing:  return "Choosing the best photos";
    case Stage::Thinking:  return "Studying the photos";
    case Stage::Checking:  return "Building it, and looking it over";
    case Stage::Mending:   return "Putting right what was wrong";
    case Stage::Polishing: return "It's made! Comparing it with the photos";
    }
    return {};
}

std::string LandmarkBuilder::took() const
{
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - m_began).count();
    return std::format("{}:{:02}", seconds / 60, seconds % 60);
}
