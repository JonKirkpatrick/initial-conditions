#include "ui/OptionsMenu.h"
#include "core/Assets.h"
#include "core/InputBindings.h"
#include "ui/Renderer2D.h"
#include "ui/Theme.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace {

constexpr std::array<const char*, 2> TABS{ "Controls", "Feel" };

// In units of a screen 1080 high
constexpr float WIDTH = 1240.0f, HEIGHT = 1040.0f, MARGIN = 40.0f, FIRST_ROW = 132.0f, LINE = 30.0f;
constexpr float COLUMN = 340.0f, COLUMNS_AT = 520.0f, TAB = 220.0f, TABS_AT = 330.0f;

} // namespace

OptionsMenu::OptionsMenu(Bindings& bindings)
    : m_bindings(bindings)
{
    rebuild();
}

void OptionsMenu::rebuild()
{
    m_rows.clear();
    if (m_tab == 0)
    {
        m_rows.push_back({ "Keys and buttons", "" });
        for (const Bindings::Control& control : m_bindings.controls())
            m_rows.push_back({ std::string(control.label), std::string(control.help), control.action });
        m_rows.push_back({ .label = "Reset the controls", .help = "Every key and button goes back to how the game came.", .pick = [this]
        {
            const Bindings::Feel kept = m_bindings.feel;
            m_bindings.reset();
            m_bindings.feel = kept;
            m_bindings.save();
            m_notice = "The controls are back to how they came";
        } });
    }
    if (m_tab == 1)
    {
        Bindings::Feel& feel = m_bindings.feel;
        m_rows.push_back({ "Looking around", "" });
        m_rows.push_back({ .label = "Mouse speed", .help = "How far the view turns with the mouse.", .amount = &feel.mouse });
        m_rows.push_back({ .label = "Stick speed", .help = "How quickly the view turns with the controller.", .amount = &feel.stick });
        m_rows.push_back({ .label = "Reverse up and down", .help = "For the view, and for the camera behind you.", .toggle = &feel.flipsLook });
        m_rows.push_back({ "Without a vehicle", "" });
        m_rows.push_back({ .label = "Turn the camera", .help = "You go where you push, as the camera sees it. With \"No\" you turn yourself, and it follows.", .toggle = &feel.orbits });
        m_rows.push_back({ .label = "Left stick turns", .help = "Only if you turn yourself. The right stick then steps to the sides. With \"No\" they swap.", .toggle = &feel.leftTurns });
        m_rows.push_back({ "Flying", "" });
        m_rows.push_back({ .label = "Pull back to climb", .help = "With the left stick of the controller. With \"No\", pushing it forward climbs.", .toggle = &feel.pullsUp });
        m_rows.push_back({ .label = "Reverse the mouse", .help = "Pulling the mouse back climbs.", .toggle = &feel.flipsFlying });
        m_rows.push_back({ .label = "Reset the feel", .help = "Everything on this tab goes back to how the game came.", .pick = [this]
        {
            m_bindings.feel = {};
            m_bindings.save();
            m_notice = "Everything here is back to how it came";
        } });
    }
    m_rows.push_back({ .label = "Done", .help = "", .pick = [this] { close(); } });
}

void OptionsMenu::open()
{
    m_isOpen = true;
    showTab(0);
}

void OptionsMenu::close()
{
    m_isOpen   = false;
    m_captures = false;
    m_wanted.reset();
    m_held = {};
}

void OptionsMenu::showTab(int tab)
{
    m_tab = std::clamp(tab, 0, static_cast<int>(TABS.size()) - 1);
    m_captures = false;
    m_wanted.reset();
    m_notice.clear();
    rebuild();
    m_row = 0;
    move(1);
}

OptionsMenu::Step OptionsMenu::stepOf(const Input& input)
{
    if (const auto* key = std::get_if<sf::Keyboard::Scancode>(&input))
    {
        using Key = sf::Keyboard::Scancode;
        switch (*key)
        {
            case Key::Up:    case Key::W:           return Step::Up;
            case Key::Down:  case Key::S:           return Step::Down;
            case Key::Left:  case Key::A:           return Step::Left;
            case Key::Right: case Key::D:           return Step::Right;
            case Key::Enter: case Key::NumpadEnter: case Key::Space: return Step::Pick;
            case Key::Backspace: case Key::Delete:  return Step::Clear;
            case Key::Escape:                       return Step::Back;
            case Key::PageDown:                     return Step::NextTab;
            case Key::PageUp:                       return Step::PreviousTab;
            default:                                return Step::None;
        }
    }
    if (const auto* button = std::get_if<PadButton>(&input))
    {
        switch (*button)
        {
            case PadButton::PadUp:    case PadButton::StickUp:    return Step::Up;
            case PadButton::PadDown:  case PadButton::StickDown:  return Step::Down;
            case PadButton::PadLeft:  case PadButton::StickLeft:  return Step::Left;
            case PadButton::PadRight: case PadButton::StickRight: return Step::Right;
            case PadButton::A:                                    return Step::Pick;
            case PadButton::X:                                    return Step::Clear;
            case PadButton::B:        case PadButton::Menu:       return Step::Back;
            case PadButton::RB:                                   return Step::NextTab;
            case PadButton::LB:                                   return Step::PreviousTab;
            default:                                              return Step::None;
        }
    }
    return Step::None;
}

void OptionsMenu::press(const Input& input, sf::Vector2f mouse)
{
    if (!m_isOpen) return;
    if (m_captures) return capture(input);

    if (std::holds_alternative<sf::Mouse::Button>(input))
    {
        // Pointing elsewhere is a no to swapping
        const std::size_t      row    = m_row;
        const Bindings::Device column = m_column;
        if (input != Input(sf::Mouse::Button::Left)) return;
        for (int tab = 0; tab < static_cast<int>(TABS.size()); ++tab)
            if (tabRect(tab).contains(mouse)) return showTab(tab);
        if (!pointAt(mouse)) return;
        if (m_wanted && (row != m_row || column != m_column)) m_wanted.reset();

        const Row& chosen = m_rows[m_row];
        if (chosen.amount != nullptr)
        {
            // Along the bar
            const sf::FloatRect bar = cellRect(m_row, 0);
            const float share = std::clamp((mouse.x - bar.position.x) / bar.size.x, 0.0f, 1.0f);
            *chosen.amount = std::round((Bindings::SLOWEST + share * (Bindings::FASTEST - Bindings::SLOWEST)) * 10.0f) / 10.0f;
            m_bindings.save();
        }
        else take(Step::Pick);
        return;
    }

    const Step step = stepOf(input);
    if (step == Step::None)
    {
        // The button that opened it in the game closes it as well
        if (m_bindings.actionOf(input) == InputAction::Options) close();
        return;
    }
    if (step == Step::Up || step == Step::Down || step == Step::Left || step == Step::Right)
    {
        constexpr float PATIENCE = 0.4f; // Seconds
        m_held        = input;
        m_untilRepeat = PATIENCE;
    }
    take(step);
}

void OptionsMenu::release(const Input& input)
{
    if (m_held == input) m_held = {};
}

void OptionsMenu::update(float dt)
{
    if (!m_isOpen || m_captures || std::holds_alternative<std::monostate>(m_held)) return;
    constexpr float EVERY = 0.09f; // Seconds
    if ((m_untilRepeat -= dt) > 0.0f) return;
    m_untilRepeat = EVERY;
    take(stepOf(m_held));
}

void OptionsMenu::take(Step step)
{
    m_notice.clear();
    if (m_wanted)
    {
        // Only a yes swaps them. Anything else leaves them alone
        const Input wanted = *m_wanted;
        m_wanted.reset();
        if (step == Step::Pick)
        {
            const std::string_view action = m_rows[m_row].action;
            m_bindings.bind(action, m_column, wanted);
            m_bindings.save();
        }
        if (step == Step::Pick || step == Step::Back) return;
    }

    switch (step)
    {
        case Step::Up:          move(-1);   break;
        case Step::Down:        move(1);    break;
        case Step::Left:        change(-1); break;
        case Step::Right:       change(1);  break;
        case Step::Pick:        pick();     break;
        case Step::Back:        close();    break;
        case Step::NextTab:     if (m_tab + 1 < static_cast<int>(TABS.size())) showTab(m_tab + 1); break;
        case Step::PreviousTab: if (m_tab > 0) showTab(m_tab - 1); break;
        case Step::Clear:
            if (m_rows[m_row].action.empty() || isFixed(m_rows[m_row], m_column)) break;
            m_bindings.clear(m_rows[m_row].action, m_column);
            m_bindings.save();
            break;
        case Step::None: break;
    }
}

void OptionsMenu::move(int way)
{
    const int count = static_cast<int>(m_rows.size());
    int row = static_cast<int>(m_row);
    do row = (row + way + count) % count;
    while (m_rows[row].isHeading());
    m_row = static_cast<std::size_t>(row);
}

void OptionsMenu::change(int way)
{
    const Row& row = m_rows[m_row];
    if (!row.action.empty()) m_column = way < 0 ? Bindings::Device::Desk : Bindings::Device::Pad;
    if (row.amount != nullptr)
    {
        *row.amount = std::clamp(std::round(*row.amount * 10.0f + static_cast<float>(way)) / 10.0f, Bindings::SLOWEST, Bindings::FASTEST);
        m_bindings.save();
    }
    if (row.toggle != nullptr)
    {
        *row.toggle = !*row.toggle;
        m_bindings.save();
    }
}

void OptionsMenu::pick()
{
    const Row& row = m_rows[m_row];
    if (row.pick)
    {
        const auto action = row.pick;
        action();
    }
    else if (row.toggle != nullptr) change(1);
    else if (!row.action.empty())
    {
        if (isFixed(row, m_column)) m_notice = "A stick always does this";
        else                        m_captures = true;
    }
}

bool OptionsMenu::isFixed(const Row& row, Bindings::Device column) const
{
    if (column != Bindings::Device::Pad) return false;
    for (const Bindings::Control& control : m_bindings.controls())
        if (control.action == row.action) return !control.fixedPad.empty();
    return false;
}

void OptionsMenu::capture(const Input& input)
{
    if (input == Input(sf::Keyboard::Scancode::Escape) || input == Input(PadButton::Menu))
    {
        m_captures = false;
        return;
    }
    if (input == Input(sf::Keyboard::Scancode::Unknown)) return; // It could not be told apart from others
    const bool isPad = std::holds_alternative<PadButton>(input);
    if (isPad != (m_column == Bindings::Device::Pad)) return; // Not from this device
    if (isPad && std::get<PadButton>(input) >= PadButton::StickUp) return;

    m_captures = false;
    if (const std::string_view reason = Bindings::reservedFor(input); !reason.empty())
    {
        m_notice = nameOf(input) + " is always for " + std::string(reason);
        return;
    }
    const std::string_view action = m_rows[m_row].action, other = m_bindings.takenBy(action, input);
    if (!other.empty())
    {
        m_wanted = input;
        return;
    }
    m_bindings.bind(action, m_column, input);
    m_bindings.save();
}

void OptionsMenu::point(sf::Vector2f mouse)
{
    if (m_isOpen && !m_captures && !m_wanted) pointAt(mouse);
}

bool OptionsMenu::pointAt(sf::Vector2f mouse)
{
    for (std::size_t i = 0; i < m_rows.size(); ++i)
    {
        if (m_rows[i].isHeading() || !rowRect(i).contains(mouse)) continue;
        m_row = i;
        if (!m_rows[i].action.empty()) m_column = mouse.x < cellRect(i, 1).position.x ? Bindings::Device::Desk : Bindings::Device::Pad;
        return true;
    }
    return false;
}

sf::FloatRect OptionsMenu::rowRect(std::size_t row) const
{
    return { m_origin + sf::Vector2f(MARGIN - 12.0f, FIRST_ROW + LINE * static_cast<float>(row)) * m_scale,
             sf::Vector2f(WIDTH - 2.0f * MARGIN + 24.0f, LINE) * m_scale };
}

sf::FloatRect OptionsMenu::cellRect(std::size_t row, int column) const
{
    const float left = COLUMNS_AT + COLUMN * static_cast<float>(column);
    return { m_origin + sf::Vector2f(left, FIRST_ROW + LINE * static_cast<float>(row) + 2.0f) * m_scale,
             sf::Vector2f(COLUMN - 12.0f, LINE - 4.0f) * m_scale };
}

sf::FloatRect OptionsMenu::tabRect(int tab) const
{
    return { m_origin + sf::Vector2f(TABS_AT + TAB * static_cast<float>(tab), 36.0f) * m_scale, sf::Vector2f(TAB - 12.0f, 44.0f) * m_scale };
}

void OptionsMenu::draw(Renderer2D& renderer, sf::Vector2u size)
{
    if (!m_isOpen) return;
    m_scale  = std::min(static_cast<float>(size.y) / 1080.0f, static_cast<float>(size.x) / (WIDTH + 40.0f));
    m_origin = { std::round((static_cast<float>(size.x) - WIDTH * m_scale) * 0.5f), std::round((static_cast<float>(size.y) - HEIGHT * m_scale) * 0.5f) };

    const auto at  = [&](float x, float y) { return m_origin + sf::Vector2f(x, y) * m_scale; };
    const auto box = [&](const sf::FloatRect& rect, sf::Color fill, sf::Color line = sf::Color::Transparent)
    {
        sf::RectangleShape shape(rect.size);
        shape.setPosition(rect.position);
        shape.setFillColor(fill);
        if (line.a > 0)
        {
            shape.setOutlineThickness(-std::max(std::round(1.5f * m_scale), 1.0f));
            shape.setOutlineColor(line);
        }
        renderer.draw(shape);
    };
    sf::Text text(Assets::Instance().getFont("Good"));
    // Share of its width that is left of the place it is given
    const auto write = [&](const std::string& words, sf::Vector2f place, float height, sf::Color color, float before = 0.0f, float widest = 0.0f)
    {
        text.setCharacterSize(static_cast<unsigned int>(std::round(height * m_scale)));
        text.setString(words);
        while (widest > 0.0f && text.getLocalBounds().size.x > widest && text.getCharacterSize() > 6) text.setCharacterSize(text.getCharacterSize() - 1);
        place.x -= text.getLocalBounds().size.x * before;
        place.y -= static_cast<float>(text.getCharacterSize()) * 0.62f; // Its middle
        text.setPosition({ std::round(place.x), std::round(place.y) });
        text.setFillColor(color);
        renderer.draw(text);
    };
    const auto faded = [](sf::Color color, std::uint8_t alpha) { color.a = alpha; return color; };

    const sf::Color active = Theme::color("active"), normal = Theme::color("normal"), quiet(165, 160, 150);
    sf::RectangleShape veil{ sf::Vector2f(size) };
    veil.setFillColor(sf::Color(0, 0, 0, 120));
    renderer.draw(veil);
    box({ m_origin, sf::Vector2f(WIDTH, HEIGHT) * m_scale }, faded(Theme::color("background-base"), 225), faded(normal, 160));

    write("Options", at(MARGIN, 58.0f), 40.0f, Theme::color("major-title"));
    for (int tab = 0; tab < static_cast<int>(TABS.size()); ++tab)
    {
        const sf::FloatRect rect = tabRect(tab);
        box(rect, sf::Color(255, 255, 255, tab == m_tab ? 28 : 8), faded(tab == m_tab ? active : quiet, 180));
        write(TABS[tab], rect.getCenter(), 22.0f, tab == m_tab ? active : quiet, 0.5f);
    }

    const auto nameIn = [&](const Bindings::Control& control, int column)
    {
        const bool isAside = control.action == InputAction::MoveLeft || control.action == InputAction::MoveRight;
        if (column == 1 && isAside && !m_bindings.feel.orbits && m_bindings.feel.leftTurns) return std::string("Right stick");
        return column == 1 && !control.fixedPad.empty() ? std::string(control.fixedPad) : nameOf(column == 0 ? control.desk : control.pad);
    };
    for (std::size_t i = 0; i < m_rows.size(); ++i)
    {
        const Row&          row      = m_rows[i];
        const sf::FloatRect line     = rowRect(i);
        const float         middle   = line.getCenter().y;
        const bool          isChosen = i == m_row;
        if (row.isHeading())
        {
            write(row.label, { at(MARGIN, 0.0f).x, middle }, 19.0f, Theme::color("cerulean"));
            if (i == 0 && m_tab == 0)
            {
                write("Keyboard and mouse", { cellRect(i, 0).getCenter().x, middle }, 16.0f, Theme::color("cerulean"), 0.5f);
                write("Controller", { cellRect(i, 1).getCenter().x, middle }, 16.0f, Theme::color("cerulean"), 0.5f);
            }
            continue;
        }
        if (isChosen) box(line, sf::Color(255, 255, 255, 22));
        write(row.label, { at(MARGIN, 0.0f).x, middle }, 19.0f, isChosen ? active : normal);

        if (!row.action.empty())
        {
            const auto& controls = m_bindings.controls();
            const auto  control  = std::find_if(controls.begin(), controls.end(), [&](const auto& c) { return c.action == row.action; });
            for (int column = 0; column < 2; ++column)
            {
                const sf::FloatRect cell    = cellRect(i, column);
                const bool          isHere  = isChosen && column == static_cast<int>(m_column);
                const bool          isStuck = column == 1 && !control->fixedPad.empty();
                box(cell, sf::Color(0, 0, 0, isStuck ? 0 : 90), isHere ? active : isStuck ? sf::Color::Transparent : faded(quiet, 70));
                std::string words = nameIn(*control, column);
                if (isHere && m_captures) words = column == 0 ? "Press a key" : "Press a button";
                if (isHere && m_wanted)   words = nameOf(*m_wanted) + "?";
                write(words, cell.getCenter(), 17.0f, isHere ? active : isStuck ? quiet : sf::Color::White, 0.5f, cell.size.x * 0.94f);
            }
        }
        if (row.amount != nullptr)
        {
            const sf::FloatRect cell  = cellRect(i, 0);
            const float         share = (*row.amount - Bindings::SLOWEST) / (Bindings::FASTEST - Bindings::SLOWEST);
            box(cell, sf::Color(0, 0, 0, 90), isChosen ? active : faded(quiet, 70));
            box({ cell.position, { cell.size.x * share, cell.size.y } }, faded(isChosen ? active : normal, 110));
            write(std::to_string(static_cast<int>(std::round(*row.amount * 100.0f))) + " %", { cellRect(i, 1).position.x + 12.0f * m_scale, middle }, 17.0f, sf::Color::White);
        }
        if (row.toggle != nullptr)
        {
            box(cellRect(i, 0), sf::Color(0, 0, 0, 90), isChosen ? active : faded(quiet, 70));
            write(*row.toggle ? "Yes" : "No", cellRect(i, 0).getCenter(), 17.0f, isChosen ? active : sf::Color::White, 0.5f);
        }
    }

    // What it does, or what is asked
    const Row&  row  = m_rows[m_row];
    std::string help = m_notice.empty() ? row.help : m_notice, keys = "Enter or A: change      Backspace or X: clear      Page keys or LB, RB: tabs      Esc or B: back";
    sf::Color   tone = m_notice.empty() ? sf::Color::White : normal;
    if (m_captures)
    {
        help = m_column == Bindings::Device::Desk ? "Press the key or mouse button for \"" + row.label + "\"" : "Press the button of the controller for \"" + row.label + "\"";
        keys = "Esc or Menu: leave it as it is";
        tone = active;
    }
    if (m_wanted)
    {
        std::string other;
        for (const Bindings::Control& control : m_bindings.controls())
            if (control.action == m_bindings.actionOf(*m_wanted)) other = control.label;
        help = nameOf(*m_wanted) + " is already for \"" + other + "\". Swap the two?";
        keys = "Enter or A: swap them      Esc or B: leave them as they are";
        tone = active;
    }
    write(help, at(WIDTH * 0.5f, HEIGHT - 62.0f), 18.0f, tone, 0.5f, (WIDTH - 2.0f * MARGIN) * m_scale);
    write(keys, at(WIDTH * 0.5f, HEIGHT - 28.0f), 14.0f, quiet, 0.5f, (WIDTH - 2.0f * MARGIN) * m_scale);
}
