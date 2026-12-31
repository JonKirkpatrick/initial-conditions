#include "ui/PanelStyle.h"
#include "ui/Theme.h"

ImVec4 PanelStyle::toImGui(const sf::Color& colour, float alpha) { return ImVec4(colour.r / 255.0f, colour.g / 255.0f, colour.b / 255.0f, alpha); }

PanelStyle::PanelStyle(ImFont* font, float alpha)
{
    const float line = font->FontSize;
    ImGui::PushFont(font);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, { line * 0.9f, line * 0.7f });
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, line * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, line * 0.3f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, { line * 0.55f, line * 0.35f });
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, { line * 0.5f, line * 0.45f });
    ImGui::PushStyleColor(ImGuiCol_WindowBg, toImGui(Theme::color("dk-best-brown"), alpha));
    ImGui::PushStyleColor(ImGuiCol_Text, toImGui(Theme::color("sky")));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, toImGui(Theme::color("sky"), 0.55f));
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0.0f, 0.0f, 0.0f, 0.35f));
    ImGui::PushStyleColor(ImGuiCol_Button, toImGui(Theme::color("best-brown")));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, toImGui(Theme::color("minor-title"), 0.55f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, toImGui(Theme::color("minor-title"), 0.8f));
}

PanelStyle::~PanelStyle()
{
    ImGui::PopStyleColor(7);
    ImGui::PopStyleVar(6);
    ImGui::PopFont();
}
