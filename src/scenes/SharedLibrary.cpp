#include "scenes/SharedLibrary.h"

#include <algorithm>
#include <fstream>
#include <iostream>
#include <iterator>
#include <nlohmann/json.hpp>

namespace fs = std::filesystem;

namespace {

// Its arguments are the folder, and then an address, a file, its most bytes and perhaps its hash, for every file. It ends with Done
constexpr const char* FETCH = R"(
set -e
cd "$1"
shift
while [ $# -gt 0 ]; do
    code=0
    if command -v curl >/dev/null; then curl -fsSL --connect-timeout 30 --speed-time 60 --speed-limit 100 --max-filesize "$3" --proto '=https,file' --proto-redir '=https' -o "$2" "$1" || code=$?
    else wget -q --https-only -O "$2" "$1" || code=$?; fi
    case $code in
        0) ;;
        8|22|37) echo "It isn't there at the moment. Try again later."; exit 1 ;; # It answered, but with an error
        *) echo "It could not be downloaded. Is this computer online?"; exit 1 ;;
    esac
    if [ "$4" != - ]; then
        if command -v sha256sum >/dev/null; then sum=$(sha256sum "$2"); else sum=$(shasum -a 256 "$2"); fi
        [ "${sum%% *}" = "$4" ] || { echo "The download is damaged, or the catalogue is older than it. Try again."; exit 1; }
    fi
    shift 4
done
echo Done
)";

constexpr const char *INDEX = "index.json", *PICTURES = "pictures.zip", *NEW = "new";
constexpr const char* FROM_GITHUB = "https://raw.githubusercontent.com/"; // The only place that a downloaded list may send the game to

std::string contentOf(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return { std::istreambuf_iterator<char>(file), {} };
}

std::string fileUrl(const fs::path& path)
{
    std::string url = "file://";
    for (const char c : path.string())
    {
        constexpr const char* HEX = "0123456789ABCDEF";
        const auto byte = static_cast<unsigned char>(c);
        if (std::isalnum(byte) || c == '/' || c == '-' || c == '_' || c == '.') url += c;
        else (url += '%') += HEX[byte >> 4], url += HEX[byte & 15];
    }
    return url;
}

} // namespace

SharedLibrary::SharedLibrary(const std::string& settings, fs::path folder, LandmarkShelf shelf)
    : m_folder(std::move(folder))
    , m_shelf(std::move(shelf))
{
    const nlohmann::json json = nlohmann::json::parse(contentOf(settings), nullptr, false);
    const auto read = [&](const char* name) { return json.is_object() && json.contains(name) && json[name].is_string() ? json[name].get<std::string>() : std::string(); };
    m_download = read("download");
    std::error_code error;
    if (const std::string local = read("folder"); !local.empty() && fs::exists(fs::path(local) / "dist" / INDEX, error))
        m_local = fs::absolute(local).lexically_normal().string();
    if (m_download.empty() && m_local.empty()) std::cerr << settings << " does not say where the catalogue is" << std::endl;
    load();
}

void SharedLibrary::load()
{
    std::error_code error;
    if (!fs::exists(m_folder / INDEX, error)) return;
    try { m_catalogue = Catalogue::of(contentOf(m_folder / INDEX)); }
    catch (const std::exception& problem) { std::cerr << m_folder.string() << ": " << problem.what() << std::endl; }
    m_pictures = filesInZip(contentOf(m_folder / PICTURES));
}

const std::string& SharedLibrary::picture(const SharedAsset& asset) const
{
    static const std::string NONE;
    const auto found = m_pictures.find(asset.folderName() + ".jpg");
    return found == m_pictures.end() ? NONE : found->second;
}

fs::path SharedLibrary::placeOf(const SharedAsset& asset) const
{
    // Named after what is in it, so a newer version never mixes with an older one
    return m_folder / "assets" / (asset.folderName() + "-" + asset.files.front().sha256.substr(0, 12));
}

fs::path SharedLibrary::folderOf(const SharedAsset& asset) const
{
    std::error_code error;
    const fs::path place = placeOf(asset);
    return fs::is_directory(place, error) ? place : fs::path();
}

void SharedLibrary::refresh()
{
    if (m_isFresh || m_isRefreshing || m_wantsRefresh) return;
    m_trouble.clear();
    m_wantsRefresh = true;
    startNext();
}

void SharedLibrary::get(const SharedAsset& asset)
{
    if (folderOf(asset).empty()) want(asset, {});
}

void SharedLibrary::keep(const SharedAsset& asset, const std::string& id) { want(asset, id); }

void SharedLibrary::want(const SharedAsset& asset, const std::string& keepAs)
{
    m_failed.erase(asset.id);
    auto found = std::ranges::find(m_wanted, asset.id, [](const Wanted& one) { return one.asset.id; });
    if (found == m_wanted.end()) found = m_wanted.insert(m_wanted.end(), Wanted{ asset, {} });
    if (!keepAs.empty() && !std::ranges::contains(found->keepAs, keepAs)) found->keepAs.push_back(keepAs);
    startNext();
}

bool SharedLibrary::isGetting(const SharedAsset& asset) const
{
    return std::ranges::any_of(m_wanted, [&](const Wanted& one) { return one.asset.id == asset.id; });
}

std::string SharedLibrary::whyNot(const SharedAsset& asset) const
{
    const auto found = m_failed.find(asset.id);
    return found == m_failed.end() ? std::string() : found->second;
}

void SharedLibrary::startNext()
{
    if (m_isRefreshing || m_isFetching || (!m_wantsRefresh && m_wanted.empty())) return;
    m_lines.clear();
    m_isRefreshing = std::exchange(m_wantsRefresh, false);
    m_isFetching   = !m_isRefreshing;
    if (m_isFetching && !folderOf(m_wanted.front().asset).empty()) return; // It is here. update() does the rest

    const fs::path fresh = m_folder / NEW;
    std::error_code error;
    fs::remove_all(fresh, error); // From a game that came to a sudden end
    fs::create_directories(fresh, error);
    std::vector<std::string> command{ "sh", "-c", FETCH, "sh", fresh.string() };
    if (m_isRefreshing)
    {
        const std::string from = m_local.empty() ? m_download : fileUrl(fs::path(m_local) / "dist");
        for (const char* name : { INDEX, PICTURES }) command.insert(command.end(), { from + "/" + name, name, "200000000", "-" });
    }
    else
    {
        const SharedAsset& asset = m_wanted.front().asset;
        const std::string  from  = m_local.empty() ? m_catalogue.filesAt() : fileUrl(m_local) + "/";
        if (m_local.empty() && !from.starts_with(FROM_GITHUB))
        {
            m_lines = { "The catalogue doesn't say where it is." };
            return;
        }
        for (const SharedAsset::File& file : asset.files) command.insert(command.end(), { from + asset.path + "/" + file.name, file.name, std::to_string(file.bytes), file.sha256 });
    }
    if (error) m_lines = { "There is no room for it in " + fs::absolute(m_folder).string() + "." };
    else if (!m_child.start(command)) m_lines = { "It could not be downloaded." };
}

bool SharedLibrary::update()
{
    if (!m_isRefreshing && !m_isFetching) return false;
    for (std::string& line : m_child.read()) m_lines.push_back(std::move(line));
    if (m_child.isRunning()) return false;
    const bool hasChanged = finish();
    startNext();
    return hasChanged;
}

bool SharedLibrary::finish()
{
    const bool     isDone = !m_lines.empty() && m_lines.back() == "Done";
    std::string    why    = isDone ? "" : m_lines.empty() ? "It could not be downloaded." : m_lines.back();
    const fs::path fresh  = m_folder / NEW;
    std::error_code error;
    if (std::exchange(m_isRefreshing, false))
    {
        try
        {
            if (!why.empty()) throw std::runtime_error(why);
            Catalogue newest = Catalogue::of(contentOf(fresh / INDEX));
            fs::rename(fresh / PICTURES, m_folder / PICTURES);
            fs::rename(fresh / INDEX, m_folder / INDEX);
            m_catalogue = std::move(newest);
            m_pictures  = filesInZip(contentOf(m_folder / PICTURES));
            m_isFresh   = true;
        }
        catch (const std::exception& problem) { m_trouble = problem.what(); }
        fs::remove_all(fresh, error);
        return true;
    }

    m_isFetching = false;
    const Wanted wanted = std::move(m_wanted.front());
    m_wanted.pop_front();
    fs::path place = folderOf(wanted.asset);
    if (place.empty() && why.empty())
    {
        place = placeOf(wanted.asset);
        fs::create_directories(place.parent_path(), error);
        fs::rename(fresh, place, error);
        if (error) why = "It could not be put into its folder: " + error.message();
    }
    if (!folderOf(wanted.asset).empty())
    {
        why.clear();
        for (const std::string& id : wanted.keepAs)
            if (!m_shelf.take(id, place)) why = "It could not be put with your landmarks.";
    }
    if (!why.empty()) m_failed[wanted.asset.id] = why;
    return true;
}
