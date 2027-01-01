#include "core/LandfallApp.h"
#include "environment/RegionFile.h"

#include <algorithm>
#include <cstdlib>
#include <format>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <unistd.h>

namespace fs = std::filesystem;

namespace {

// Its arguments are the folder, the address and the name of the file. It says how far it is, and ends with Done
constexpr const char* FETCH = R"(
exec 2>&1
set -e
cd "$1"
get() {
    if command -v curl >/dev/null; then curl -fsSL --connect-timeout 30 --proto '=https,file' --proto-redir '=https' -o "$2" "$1"
    else wget -q --https-only -O "$2" "$1"; fi
}
get "$2/$3.sha256" sum || case $? in
    8|22) echo "GitHub has no Landfall for this computer at the moment. Try again later."; exit 1 ;; # It answered, but with an error
    *) echo "It could not be downloaded. Is this computer online?"; exit 1 ;;
esac
get "$2/$3" "$3" || { echo "The download broke off. Try again."; exit 1; }
if command -v sha256sum >/dev/null; then sha256sum -c sum >/dev/null || bad=1
else shasum -a 256 -c sum >/dev/null || bad=1; fi
[ -z "$bad" ] || { echo "The download is damaged. Try again."; exit 1; }
echo Unpacking
case "$3" in
    *.zip) ditto -x -k "$3" app ;;
    *) mkdir app && tar -xf "$3" -C app ;;
esac
rm "$3" sum
echo Done
)";

bool isProgram(const fs::path& path)
{
    std::error_code error;
    return fs::is_regular_file(path, error) && access(path.c_str(), X_OK) == 0;
}

} // namespace

LandfallApp::LandfallApp(const std::string& settings)
{
    std::ifstream file(settings);
    const nlohmann::json json = nlohmann::json::parse(file, nullptr, false);
    const auto read = [&](const char* name) { return json.is_object() && json.contains(name) && json[name].is_string() ? json[name].get<std::string>() : std::string(); };
    m_download = read("download");
    if (m_download.empty()) std::cerr << settings << " does not say where to download Landfall from" << std::endl;

    if (const std::string program = read("program"); !program.empty()) m_places.push_back(program);
#ifdef __APPLE__
    m_places.push_back("/Applications/Landfall.app/Contents/MacOS/landfall");
    if (const char* home = std::getenv("HOME")) m_places.push_back(fs::path(home) / "Applications/Landfall.app/Contents/MacOS/landfall");
#endif
    const char* path = std::getenv("PATH");
    std::istringstream folders(path != nullptr ? path : "");
    for (std::string folder; std::getline(folders, folder, ':');)
        if (!folder.empty()) m_places.push_back(fs::path(folder) / "landfall");
}

std::string LandfallApp::archive()
{
#if defined(__APPLE__) && defined(__aarch64__)
    return "landfall-macos-arm64.zip";
#elif defined(__APPLE__)
    return "landfall-macos-x86_64.zip";
#elif defined(__linux__) && defined(__x86_64__)
    return "landfall-linux-x86_64.tar.xz";
#else
    return {};
#endif
}

fs::path LandfallApp::programIn(const fs::path& folder)
{
#ifdef __APPLE__
    return folder / "Landfall.app/Contents/MacOS/landfall";
#else
    return folder / "landfall/landfall";
#endif
}

bool LandfallApp::isOwn() const { return isReady() && m_program == fs::absolute(programIn(m_own)); }

void LandfallApp::look()
{
    if (m_state == State::Ready && isProgram(m_program)) return;
    if (m_state == State::Looking || m_state == State::Fetching) return;
    m_trouble.clear();
    m_version.clear();
    m_state = State::Looking;
    m_toTry.clear();
    for (const fs::path& place : m_places)
        if (isProgram(place)) m_toTry.push_back(fs::absolute(place).lexically_normal());
    // The one that the settings name comes first, then the game's own, then whatever is installed
    const auto own = fs::absolute(programIn(m_own));
    if (isProgram(own)) m_toTry.insert(m_toTry.begin() + (!m_places.empty() && isProgram(m_places.front()) ? 1 : 0), own);
    std::ranges::reverse(m_toTry);
    tryNext();
}

void LandfallApp::tryNext()
{
    m_lines.clear();
    while (!m_toTry.empty())
    {
        m_trying = m_toTry.back();
        m_toTry.pop_back();
        if (m_child.start({ m_trying.string(), "version" })) return;
    }
    m_state = State::Missing;
}

void LandfallApp::judge()
{
    std::string version, format;
    for (const std::string& line : m_lines)
    {
        if (line.starts_with("landfall ")) version = line.substr(9);
        if (line.starts_with("region format ")) format = line.substr(14);
    }
    const bool fits = !version.empty() && format == std::to_string(RegionFile::VERSION);
    if (!m_isTryingNew)
    {
        if (fits) m_program = m_trying, m_version = version, m_trouble.clear(), m_state = State::Ready;
        else
        {
            m_trouble = "The Landfall at " + m_trying.string() + " does not fit this game.";
            tryNext();
        }
        return;
    }

    m_isTryingNew = false;
    std::error_code error;
    if (fits)
    {
        fs::remove_all(m_own, error);
        fs::rename(m_new / "app", m_own, error);
        if (!error) m_program = fs::absolute(programIn(m_own)), m_version = version, m_state = State::Ready;
        else
        {
            m_trouble = "Landfall could not be put into its folder: " + error.message();
            m_state   = State::Missing;
        }
    }
    else
    {
        m_trouble = format.empty() ? "The Landfall that was downloaded does not run on this computer." : "The newest Landfall is made for a newer version of this game. Update the game first.";
        m_state   = m_before;
    }
    fs::remove_all(m_new, error);
}

void LandfallApp::fetch()
{
    if (m_state == State::Fetching || m_state == State::Looking || !canFetch()) return;
    m_before = isReady() ? State::Ready : State::Missing;
    m_trouble.clear();
    m_lines.clear();
    std::error_code error;
    fs::remove_all(m_new, error); // From a game that came to a sudden end
    fs::create_directories(m_new, error);
    if (!error && m_child.start({ "sh", "-c", FETCH, "sh", m_new.string(), m_download, archive() })) m_state = State::Fetching;
    else m_trouble = "There is no room for Landfall in " + fs::absolute(m_new).string() + ".", m_state = m_before;
}

void LandfallApp::stop()
{
    if (m_state != State::Fetching) return;
    m_child.stop();
    m_isTryingNew = false;
    m_state = m_before;
    std::error_code error;
    fs::remove_all(m_new, error);
}

void LandfallApp::unpacked()
{
    if (!m_lines.empty() && m_lines.back() == "Done")
    {
        m_lines.clear();
        m_isTryingNew = true;
        m_trying      = fs::absolute(programIn(m_new / "app"));
        if (!isProgram(m_trying) || !m_child.start({ m_trying.string(), "version" })) judge();
        return;
    }
    m_trouble = m_lines.empty() || m_lines.back() == "Unpacking" ? "Landfall could not be unpacked." : m_lines.back();
    m_state   = m_before;
    std::error_code error;
    fs::remove_all(m_new, error);
}

void LandfallApp::update()
{
    if (m_state != State::Looking && m_state != State::Fetching) return;
    for (std::string& line : m_child.read()) m_lines.push_back(std::move(line));
    if (m_child.isRunning()) return;
    if (m_state == State::Fetching && !m_isTryingNew) unpacked();
    else judge();
}

std::string LandfallApp::progress() const
{
    if (m_isTryingNew) return "Trying it out";
    if (!m_lines.empty() && m_lines.back() == "Unpacking") return "Unpacking";
    std::error_code error;
    const auto bytes = fs::file_size(m_new / archive(), error);
    return error ? "Connecting" : std::format("{:.0f} MB", static_cast<double>(bytes) / 1e6);
}
