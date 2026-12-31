#include <GL/glew.h>
#include "ui/ImGuiLayer.h"
#include "thirdparty/imgui/imgui.h"
#include "thirdparty/imgui/imgui_impl_opengl3.h"

#include <SFML/Window/Clipboard.hpp>
#include <algorithm>
#include <cfloat>
#include <cstring>
#include <stdexcept>
#include <string>

namespace
{
using Key = sf::Keyboard::Key;

/// Maps a key in the range that starts at `first` to the matching ImGui key.
ImGuiKey offsetKey(Key key, Key first, ImGuiKey imguiFirst)
{
    return static_cast<ImGuiKey>(imguiFirst + (static_cast<int>(key) - static_cast<int>(first)));
}

ImGuiKey toImGuiKey(Key key)
{
    if (key >= Key::A && key <= Key::Z)                { return offsetKey(key, Key::A, ImGuiKey_A); }
    if (key >= Key::Num0 && key <= Key::Num9)          { return offsetKey(key, Key::Num0, ImGuiKey_0); }
    if (key >= Key::Numpad0 && key <= Key::Numpad9)    { return offsetKey(key, Key::Numpad0, ImGuiKey_Keypad0); }
    if (key >= Key::F1 && key <= Key::F15)             { return offsetKey(key, Key::F1, ImGuiKey_F1); }

    switch (key)
    {
        case Key::Tab:        return ImGuiKey_Tab;
        case Key::Left:       return ImGuiKey_LeftArrow;
        case Key::Right:      return ImGuiKey_RightArrow;
        case Key::Up:         return ImGuiKey_UpArrow;
        case Key::Down:       return ImGuiKey_DownArrow;
        case Key::PageUp:     return ImGuiKey_PageUp;
        case Key::PageDown:   return ImGuiKey_PageDown;
        case Key::Home:       return ImGuiKey_Home;
        case Key::End:        return ImGuiKey_End;
        case Key::Insert:     return ImGuiKey_Insert;
        case Key::Delete:     return ImGuiKey_Delete;
        case Key::Backspace:  return ImGuiKey_Backspace;
        case Key::Space:      return ImGuiKey_Space;
        case Key::Enter:      return ImGuiKey_Enter;
        case Key::Escape:     return ImGuiKey_Escape;
        case Key::Apostrophe: return ImGuiKey_Apostrophe;
        case Key::Comma:      return ImGuiKey_Comma;
        case Key::Hyphen:     return ImGuiKey_Minus;
        case Key::Period:     return ImGuiKey_Period;
        case Key::Slash:      return ImGuiKey_Slash;
        case Key::Semicolon:  return ImGuiKey_Semicolon;
        case Key::Equal:      return ImGuiKey_Equal;
        case Key::LBracket:   return ImGuiKey_LeftBracket;
        case Key::Backslash:  return ImGuiKey_Backslash;
        case Key::RBracket:   return ImGuiKey_RightBracket;
        case Key::Grave:      return ImGuiKey_GraveAccent;
        case Key::Pause:      return ImGuiKey_Pause;
        case Key::Menu:       return ImGuiKey_Menu;
        case Key::Add:        return ImGuiKey_KeypadAdd;
        case Key::Subtract:   return ImGuiKey_KeypadSubtract;
        case Key::Multiply:   return ImGuiKey_KeypadMultiply;
        case Key::Divide:     return ImGuiKey_KeypadDivide;
        case Key::LControl:   return ImGuiKey_LeftCtrl;
        case Key::LShift:     return ImGuiKey_LeftShift;
        case Key::LAlt:       return ImGuiKey_LeftAlt;
        case Key::LSystem:    return ImGuiKey_LeftSuper;
        case Key::RControl:   return ImGuiKey_RightCtrl;
        case Key::RShift:     return ImGuiKey_RightShift;
        case Key::RAlt:       return ImGuiKey_RightAlt;
        case Key::RSystem:    return ImGuiKey_RightSuper;
        default:              return ImGuiKey_None;
    }
}

/// The modifier a key acts as, or `ImGuiKey_None` for ordinary keys.
ImGuiKey toImGuiModifier(Key key)
{
    switch (key)
    {
        case Key::LControl: case Key::RControl: return ImGuiMod_Ctrl;
        case Key::LShift:   case Key::RShift:   return ImGuiMod_Shift;
        case Key::LAlt:     case Key::RAlt:     return ImGuiMod_Alt;
        case Key::LSystem:  case Key::RSystem:  return ImGuiMod_Super;
        default:                                return ImGuiKey_None;
    }
}

/// Handles both `KeyPressed` and `KeyReleased`, which have the same members.
template <typename KeyEvent>
void addKeyEvent(const KeyEvent& event, bool down)
{
    ImGuiIO& io = ImGui::GetIO();

    // The event's modifier flags may not yet include a modifier that is itself changing.
    const ImGuiKey modifier = toImGuiModifier(event.code);
    if (modifier != ImGuiKey_None)
    {
        io.AddKeyEvent(modifier, down);
    }
    else
    {
        io.AddKeyEvent(ImGuiMod_Ctrl,  event.control);
        io.AddKeyEvent(ImGuiMod_Shift, event.shift);
        io.AddKeyEvent(ImGuiMod_Alt,   event.alt);
        io.AddKeyEvent(ImGuiMod_Super, event.system);
    }

    const ImGuiKey key = toImGuiKey(event.code);
    if (key != ImGuiKey_None) { io.AddKeyEvent(key, down); }
}

void addMouseButtonEvent(sf::Mouse::Button button, bool down)
{
    switch (button)
    {
        case sf::Mouse::Button::Left:   ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, down);   break;
        case sf::Mouse::Button::Right:  ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Right, down);  break;
        case sf::Mouse::Button::Middle: ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Middle, down); break;
        default: break;
    }
}
}

ImGuiLayer::ImGuiLayer(sf::Window& window)
    : m_window(window)
{
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();

    if (!ImGui_ImplOpenGL3_Init("#version 410 core"))
    {
        ImGui::DestroyContext();
        throw std::runtime_error("Failed to initialize ImGui's OpenGL backend");
    }

    ImGuiIO& io = ImGui::GetIO();
    io.BackendPlatformName = "initial_conditions_sfml";
    io.BackendFlags |= ImGuiBackendFlags_HasMouseCursors;

    io.Fonts->AddFontDefault();
    static constexpr ImWchar LETTERS[] = { 0x20, 0x17F, 0x2010, 0x2026, 0 }; // Of Europe, with dashes and quotation marks
    m_readingFont = io.Fonts->AddFontFromFileTTF("fonts/good-timing-bd.otf", std::max(static_cast<float>(window.getSize().y) / 54.0f, 15.0f), nullptr, LETTERS);
    if (m_readingFont == nullptr) m_readingFont = io.Fonts->Fonts[0];

    ImGuiPlatformIO& platform = ImGui::GetPlatformIO();
    platform.Platform_SetClipboardTextFn = [](ImGuiContext*, const char* text) {
        sf::Clipboard::setString(sf::String::fromUtf8(text, text + std::strlen(text)));
    };
    platform.Platform_GetClipboardTextFn = [](ImGuiContext*) -> const char* {
        static std::string clipboard; // ImGui reads the text after this returns
        const auto utf8 = sf::Clipboard::getString().toUtf8();
        clipboard.assign(utf8.begin(), utf8.end());
        return clipboard.c_str();
    };

    const auto loadCursor = [this](ImGuiMouseCursor shape, sf::Cursor::Type type) {
        m_cursors[shape] = sf::Cursor::createFromSystem(type);
    };
    static_assert(ImGuiMouseCursor_Hand < kCursorCount);
    loadCursor(ImGuiMouseCursor_Arrow,      sf::Cursor::Type::Arrow);
    loadCursor(ImGuiMouseCursor_TextInput,  sf::Cursor::Type::Text);
    loadCursor(ImGuiMouseCursor_ResizeAll,  sf::Cursor::Type::SizeAll);
    loadCursor(ImGuiMouseCursor_ResizeNS,   sf::Cursor::Type::SizeVertical);
    loadCursor(ImGuiMouseCursor_ResizeEW,   sf::Cursor::Type::SizeHorizontal);
    loadCursor(ImGuiMouseCursor_ResizeNESW, sf::Cursor::Type::SizeBottomLeftTopRight);
    loadCursor(ImGuiMouseCursor_ResizeNWSE, sf::Cursor::Type::SizeTopLeftBottomRight);
    loadCursor(ImGuiMouseCursor_Hand,       sf::Cursor::Type::Hand);
}

ImGuiLayer::~ImGuiLayer()
{
    ImGui_ImplOpenGL3_Shutdown();
    ImGui::DestroyContext();
}

void ImGuiLayer::processEvent(const sf::Event& event)
{
    ImGuiIO& io = ImGui::GetIO();

    if (const auto* moved = event.getIf<sf::Event::MouseMoved>())
    {
        io.AddMousePosEvent(static_cast<float>(moved->position.x), static_cast<float>(moved->position.y));
    }
    else if (event.is<sf::Event::MouseLeft>())
    {
        io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    }
    else if (const auto* pressed = event.getIf<sf::Event::MouseButtonPressed>())
    {
        addMouseButtonEvent(pressed->button, true);
    }
    else if (const auto* released = event.getIf<sf::Event::MouseButtonReleased>())
    {
        addMouseButtonEvent(released->button, false);
    }
    else if (const auto* scrolled = event.getIf<sf::Event::MouseWheelScrolled>())
    {
        if (scrolled->wheel == sf::Mouse::Wheel::Vertical) { io.AddMouseWheelEvent(0.f, scrolled->delta); }
        else                                               { io.AddMouseWheelEvent(scrolled->delta, 0.f); }
    }
    else if (const auto* keyPressed = event.getIf<sf::Event::KeyPressed>())
    {
        addKeyEvent(*keyPressed, true);
    }
    else if (const auto* keyReleased = event.getIf<sf::Event::KeyReleased>())
    {
        addKeyEvent(*keyReleased, false);
    }
    else if (const auto* text = event.getIf<sf::Event::TextEntered>())
    {
        constexpr char32_t kDelete = 127;
        if (text->unicode >= U' ' && text->unicode != kDelete) { io.AddInputCharacter(text->unicode); }
    }
    else if (event.is<sf::Event::FocusLost>())
    {
        io.AddFocusEvent(false);
    }
    else if (event.is<sf::Event::FocusGained>())
    {
        io.AddFocusEvent(true);
    }
}

void ImGuiLayer::beginFrame(sf::Time dt, bool mouseCaptured)
{
    ImGuiIO& io = ImGui::GetIO();
    if (mouseCaptured)
    {
        io.ConfigFlags |= ImGuiConfigFlags_NoMouse;
    }
    else
    {
        io.ConfigFlags &= ~ImGuiConfigFlags_NoMouse;
        updateCursor(); // Not while captured, because it can make the hidden cursor visible
    }

    const sf::Vector2u size = m_window.getSize();
    io.DisplaySize = ImVec2(static_cast<float>(size.x), static_cast<float>(size.y));
    io.DeltaTime   = std::max(dt.asSeconds(), 1e-6f); // ImGui rejects zero

    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();
}

void ImGuiLayer::render()
{
    ImGui::Render();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

bool ImGuiLayer::wantsMouse() const
{
    return ImGui::GetIO().WantCaptureMouse;
}

void ImGuiLayer::updateCursor()
{
    int shape = ImGui::GetMouseCursor();
    if (shape < 0 || shape >= static_cast<int>(kCursorCount) || !m_cursors[shape])
    {
        shape = ImGuiMouseCursor_Arrow;
    }
    if (shape == m_currentCursor || !m_cursors[shape]) { return; }

    m_window.setMouseCursor(*m_cursors[shape]);
    m_currentCursor = shape;
}
