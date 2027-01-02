#include "scenes/LandmarkQueue.h"

#include <algorithm>
#include <format>
#include <iostream>
#include <nlohmann/json.hpp>

LandmarkQueue::LandmarkQueue(const std::string& settings, const std::string& program, LandmarkShelf shelf, const std::string& work)
    : m_settings(std::filesystem::absolute(settings))
    , m_program(std::filesystem::absolute(program))
    , m_folder(work.empty() ? std::filesystem::path() : std::filesystem::absolute(work))
    , m_shelf(std::move(shelf))
{}

// -------------------------------------------------------------------------
// What it can do
// -------------------------------------------------------------------------

bool LandmarkQueue::isAbout(const std::string& region) const { return m_region == std::filesystem::absolute(region); }

void LandmarkQueue::look(const std::string& region)
{
    if (isWorking()) return;
    if (!isAbout(region)) m_known.clear(), m_trouble.clear(), m_result.clear(), m_missing.clear();
    m_region = std::filesystem::absolute(region);
    add({ { "show" }, {} });
}

void LandmarkQueue::find()
{
    if (!isWorking()) add({ { "find", "--wait" }, Work::Find });
}

void LandmarkQueue::choose(const std::string& id, bool isToBeMade)
{
    const auto found = m_known.find(id);
    if (isWorking() || found == m_known.end() || !found->second.isToBeMade) return;
    found->second.isToBeMade = isToBeMade; // The program says so as well, in a moment
    add({ { isToBeMade ? "take" : "skip", id }, {} });
}

void LandmarkQueue::make(const std::vector<std::string>& ids)
{
    if (isWorking() || ids.empty()) return;
    std::vector<std::string> words{ "build" };
    words.insert(words.end(), ids.begin(), ids.end());
    words.push_back("--wait");
    add({ std::move(words), Work::Make });
}

void LandmarkQueue::stop()
{
    if (!isWorking()) return;
    m_child.stop();
    m_work.reset();
    m_isRunningWork = false;
    m_paused.clear(), m_id.clear();
    look(m_region.string());
}

void LandmarkQueue::add(Job job)
{
    if (job.work)
    {
        m_work   = job.work;
        m_number = m_of = 0;
        m_began  = std::chrono::steady_clock::now();
        m_id.clear(), m_step.clear(), m_paused.clear(), m_trouble.clear(), m_result.clear(), m_missing.clear();
    }
    m_jobs.push_back(std::move(job));
    if (!m_child.isRunning()) next();
}

void LandmarkQueue::next()
{
    if (m_jobs.empty()) return;
    const Job job = std::move(m_jobs.front());
    m_jobs.pop_front();
    m_isRunningWork = job.work.has_value();
    m_hasAnswered   = false;

    std::vector<std::string> words{ "python3", m_program.string(), job.words[0], m_region.string() };
    words.insert(words.end(), job.words.begin() + 1, job.words.end());
    words.insert(words.end(), { "--game", "--settings", m_settings.string(), "--shelf", std::filesystem::absolute(m_shelf.folder()).string() });
    if (!m_folder.empty()) words.insert(words.end(), { "--work", m_folder.string() });
    if (std::filesystem::exists(m_program) && m_child.start(words, "go")) return;

    m_trouble = std::filesystem::exists(m_program) ? "Python 3 is missing. Install it from python.org." : "A part of the game is missing. It should be at " + m_program.string() + ".";
    m_jobs.clear();
    m_work.reset();
    m_isRunningWork = false;
}

// -------------------------------------------------------------------------
// What it hears
// -------------------------------------------------------------------------

bool LandmarkQueue::update()
{
    if (!m_child.isRunning()) return false;
    bool isNew = false;
    for (const std::string& line : m_child.read()) isNew |= hear(line);
    if (m_child.isRunning()) return isNew;

    if (!m_hasAnswered) m_trouble = "It stopped by itself. The terminal may say why.";
    if (m_isRunningWork) m_work.reset(), m_id.clear(), m_paused.clear();
    m_isRunningWork = false;
    next();
    return true;
}

bool LandmarkQueue::hear(const std::string& line)
{
    const nlohmann::json said = nlohmann::json::parse(line, nullptr, false);
    if (!said.is_object()) return false;
    const auto learn = [&](const nlohmann::json& one)
    {
        Known known{ one.at("state"), one.at("why"), {}, one.at("sheet").get<std::string>() };
        if (one.at("tick").is_boolean()) known.isToBeMade = one.at("tick").get<bool>();
        m_known.insert_or_assign(one.at("id").get<std::string>(), std::move(known));
    };
    const auto price = [](const nlohmann::json& of) { return Price{ of.value("dollars", 0.0), of.value("minutes", 0.0), of.value("tokens", 0.0) }; };
    try
    {
        const std::string is = said.value("is", "");
        if (is == "list")
        {
            m_known.clear();
            for (const nlohmann::json& one : said.at("landmarks")) learn(one);
            m_one         = price(said.at("one"));
            m_check       = price(said.at("check"));
            m_hasAnswered = true;
            return true;
        }
        if (is == "mark")
        {
            learn(said);
            m_hasAnswered |= !m_isRunningWork;
            return true;
        }
        if (is == "working")
        {
            m_id     = said.at("id");
            m_number = said.at("number");
            m_of     = said.at("of");
            m_step   = "photos";
        }
        else if (is == "step") m_step = said.at("step");
        else if (is == "paused") 
        {
            m_paused = said.at("why").get<std::string>();
            if (!m_paused.empty() && std::string(".!?").find(m_paused.back()) == std::string::npos) m_paused += '.';
            m_paused += " Trying again at " + said.at("until").get<std::string>() + ".";
        }
        else if (is == "going") m_paused.clear();
        else if (is == "done") m_result = std::format("Made {} of {}. What is made stands in the world the next time you start or resume a game here.", said.at("made").get<int>(), said.at("of").get<int>());
        else if (is == "failed") m_trouble = said.at("why"), m_hasAnswered = true;
        else if (is == "missing")
        {
            m_hasAnswered = true;
            for (const nlohmann::json& one : said.at("what")) m_missing.push_back({ one.at("what"), one.at("how") });
        }
    }
    catch (const nlohmann::json::exception& error) { std::cerr << "batch.py said something odd: " << error.what() << std::endl; }
    return false;
}

const LandmarkQueue::Known* LandmarkQueue::known(const std::string& id) const
{
    const auto found = m_known.find(id);
    return found == m_known.end() ? nullptr : &found->second;
}

std::size_t LandmarkQueue::unchecked() const
{
    return static_cast<std::size_t>(std::ranges::count_if(m_known, [](const auto& one) { return one.second.state == "unchecked"; }));
}

std::string LandmarkQueue::progress() const
{
    if (m_id.empty())          return "Getting ready";
    if (m_step == "judging")   return "Seeing whether its photos are good enough";
    if (m_step == "thinking")  return "Studying its photos";
    if (m_step == "checking")  return "Building it, and looking it over";
    if (m_step == "mending")   return "Putting right what was wrong";
    if (m_step == "polishing") return "Comparing it with its photos";
    return "Looking for photos of it";
}

std::string LandmarkQueue::took() const
{
    const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - m_began).count();
    return seconds < 3600 ? std::format("{}:{:02}", seconds / 60, seconds % 60) : std::format("{}:{:02}:{:02}", seconds / 3600, seconds / 60 % 60, seconds % 60);
}
