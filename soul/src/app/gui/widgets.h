#pragma once

#include "tools.h"
#include "types.h"

#include <span>

#include <imgui/imgui.h>

namespace soul::app::widgets
{
  struct ToolRenderer
  {
    static auto command_palette(Palette& palette, bool open, std::span<const Command> actions)
      -> int;
    static auto activity_panel(Activity& activity,
                               const char* status,
                               float progress,
                               bool cancellable) -> Activity::Action;
    static void image_interaction(ImageView& view, bool compare);
  };

  namespace color
  {
    inline constexpr ImU32 PANEL   = IM_COL32(25, 27, 33, 255);
    inline constexpr ImU32 SURFACE = IM_COL32(39, 42, 51, 255);
    inline constexpr ImU32 LINE    = IM_COL32(55, 59, 70, 255);
    inline constexpr ImU32 TEXT    = IM_COL32(240, 243, 250, 255);
    inline constexpr ImU32 MUTED   = IM_COL32(164, 172, 189, 255);
    inline constexpr ImU32 BLUE    = IM_COL32(48, 116, 241, 255);
    inline constexpr ImU32 AXIS[]  = {
      IM_COL32(255, 92, 105, 255), IM_COL32(99, 224, 149, 255), IM_COL32(87, 161, 255, 255)};
  }

  void apply_theme();

  auto section(ImStrv label, ImStrv glyph, SectionState initial = SectionState::COLLAPSED) -> bool;
  auto color_field(ImStrv label, std::span<float, 3> rgb) -> bool;

  struct Choice
  {
    ImStrv label;
    ImTextureID texture{};
    ImU32 tint  = IM_COL32_WHITE;
    bool sphere = false;
  };

  auto search_results(SearchState& state, std::span<const Choice> options, int& selected) -> bool;

  struct SearchPicker : SearchState
  {
    auto draw(ImStrv label, std::span<const Choice> options, int& selected) -> bool;
  };

  auto segments(ImStrv id, std::span<const char* const> labels, int& selected, float width) -> bool;

  void timing_bars(std::span<const PassTiming> passes);

  auto begin_dropdown(ImStrv label,
                      ImStrv preview,
                      float min_field_em   = 7.f,
                      const Choice* choice = nullptr) -> bool;
  auto dropdown_option(ImStrv label,
                       bool selected,
                       const Choice* choice = nullptr,
                       bool highlighted     = false) -> bool;
  void end_dropdown();

  template <typename Name>
  auto dropdown(ImStrv label, int& selected, std::span<const Name> names, float min_field_em = 7.f)
    -> bool
  {
    const auto name = [&](int i)
    {
      const auto& text = names[i];
      return ImStrv(text.data(), text.data() + text.size());
    };
    const int before = selected;
    const bool valid = before >= 0 && size_t(before) < names.size();
    ImGui::BeginDisabled(names.empty());
    if (begin_dropdown(label, valid ? name(before) : ImStrv(""), min_field_em))
    {
      for (int i = 0; i < int(names.size()); ++i)
      {
        ImGui::PushID(i);
        if (dropdown_option(name(i), i == before))
        {
          selected = i;
        }
        ImGui::PopID();
      }
      end_dropdown();
    }
    ImGui::EndDisabled();
    return before != selected;
  }

  void draw_field_chevron(ImDrawList* draw, ImVec2 end, bool open, bool hovered);

  auto property_label(ImStrv label, float min_field_em = 7.f) -> float;
  auto property(ImStrv label, float& value) -> bool;
  auto property(ImStrv label, int& value) -> bool;
  auto property(ImStrv label, bool& value) -> bool;
  auto property(ImStrv label, std::span<int, 3> value) -> bool;
  auto property(ImStrv label, std::span<float, 3> value) -> bool;
  auto property_range(ImStrv label, int& value, int low, int high) -> bool;
  auto property_range(
    ImStrv label, float& value, float low, float high, const char* format = "%.3f") -> bool;
  void property_text(ImStrv label, ImStrv value);

  auto slider(ImStrv label, float& value, float low, float high, const char* format = "%.2f")
    -> bool;

  auto icon_button(ImStrv glyph, float side) -> bool;
  auto pie_menu(ImStrv id, std::span<const PieItem> items) -> int;

  namespace section_icon
  {
    inline constexpr auto LOCAL    = "\xee\xa2\x9f";
    inline constexpr auto WORLD    = "\xee\xa0\x8b";
    inline constexpr auto MESH     = "\xee\xa7\xbe";
    inline constexpr auto LIGHT    = "\xee\x83\xb0";
    inline constexpr auto LAYERS   = "\xee\x94\xbb";
    inline constexpr auto MATERIAL = "\xee\x90\x8a";
    inline constexpr auto SETTINGS = "\xee\x90\xa9";
    inline constexpr auto KEYBOARD = "\xee\x8c\x92";
  }

  void item_help(ImStrv heading, ImStrv detail, ImStrv shortcut = "");

  struct OverlayStyle
  {
    bool transparent       = true;
    bool transparent_icons = false;
  };

  auto begin_overlay(ImStrv id, ImVec2 position, ImVec2 size, const OverlayStyle& style) -> bool;
  void end_overlay();
  auto icon_button(
    ImStrv id, ImStrv glyph, ImStrv tooltip, bool selected, const OverlayStyle& style) -> bool;

  void dock_workspace(ImGuiID id, const Workspace& windows, bool reset = false);
}
