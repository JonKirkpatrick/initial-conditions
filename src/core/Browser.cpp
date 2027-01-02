#include "core/Browser.h"

namespace {

// Its argument is the address. The browser gets a session of its own, so that it isn't stopped along with this
#ifdef __APPLE__
constexpr const char* OPEN = R"(open "$1" >/dev/null 2>&1 || echo "Your browser didn't open.")";
#else
constexpr const char* OPEN = R"(
command -v xdg-open >/dev/null || { echo "Your browser could not be found."; exit; }
if command -v setsid >/dev/null; then setsid -f xdg-open "$1" >/dev/null 2>&1 </dev/null
else nohup xdg-open "$1" >/dev/null 2>&1 </dev/null & fi
)";
#endif

} // namespace

void Browser::open(const std::string& address)
{
    m_trouble.clear();
    if (!address.starts_with("https://") || !m_child.start({ "sh", "-c", OPEN, "open", address })) m_trouble = "Your browser didn't open.";
}

const std::string& Browser::trouble()
{
    for (const std::string& line : m_child.read()) m_trouble = line;
    return m_trouble;
}
