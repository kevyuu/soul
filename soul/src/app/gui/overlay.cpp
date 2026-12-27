#include "tools.h"
#include "widgets.h"

namespace soul::app::widgets
{
  auto begin_overlay(ImStrv id, ImVec2 position, ImVec2 size, const OverlayStyle& style) -> bool
  {
    ImGui::SetCursorScreenPos(position);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {6, 6});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4, 4});
    ImGui::PushStyleColor(ImGuiCol_Border, IM_COL32(255, 255, 255, 32));
    ImGui::PushStyleColor(ImGuiCol_ChildBg,
                          style.transparent ? IM_COL32(16, 18, 24, 156) : color::PANEL);
    const bool show = ImGui::BeginChild(
      id,
      size,
      ImGuiChildFlags_Borders,
      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoMove);
    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(2);
    return show;
  }

  void end_overlay()
  {
    ImGui::EndChild();
  }

  auto icon_button(
    ImStrv id, ImStrv glyph, ImStrv tooltip, bool selected, const OverlayStyle& style) -> bool
  {
    ImGui::PushID(id);
    ImGui::PushStyleColor(ImGuiCol_Button, selected ? color::BLUE : 0u);
    ImGui::PushStyleColor(ImGuiCol_Text,
                          style.transparent_icons && !selected ? IM_COL32(239, 245, 255, 145)
                                                               : color::TEXT);
    const bool clicked = icon_button(glyph, ImGui::GetFrameHeight() + 4);
    ImGui::PopStyleColor(2);
    item_help(id, tooltip);
    ImGui::PopID();
    return clicked;
  }
}
