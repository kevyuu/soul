#include "viewport.h"

#include <cstdio>

#include <imgui/imgui_internal.h>

namespace soul::app::widgets
{
  namespace
  {
    constexpr float TAP_SECONDS  = .2f;
    constexpr PieItem ACTIONS[]  = {{"Move", "\xee\xa2\x9f"},
                                    {"Rotate", "\xee\x90\x9a"},
                                    {"Scale", "\xee\x95\xab"},
                                    {"Gizmo", "\xee\xa3\xb4"},
                                    {"Panels", "\xee\xa4\x9c"},
                                    {"Icons", "\xee\x94\xbb"}};
    constexpr const char* TIPS[] = {
      "Drag an axis or plane to translate the selection. Press G to activate.",
      "Drag a ring to rotate around its axis. Press R to activate.",
      "Drag the center for uniform scale or an axis for one dimension. Tap S to activate.",
      "Show or hide transform handles on the selected entity.",
      "Toggle translucent backgrounds on viewport controls.",
      "Dim inactive icons independently of the panel backgrounds."};

    struct Steps
    {
      float& current;
      const char* title;
      const char* format;
      float multiplier;
      float choices[5];

      void label(char* buffer, size_t size, float value) const
      {
        std::snprintf(buffer, size, format, value * multiplier);
      }
    };

    auto steps_for(Tool tool, GizmoSettings& settings) -> Steps
    {
      switch (tool)
      {
      case Tool::MOVE:
        return {settings.move_step, "Move increment", "%.3g u", 1, {.01f, .1f, .25f, .5f, 1}};
      case Tool::ROTATE:
        return {
          settings.rotation_degrees, "Rotate increment", "%.0f\xc2\xb0", 1, {1, 5, 15, 30, 45}};
      case Tool::SCALE:
        return {
          settings.scale_step, "Scale increment", "%.0f%%", 100, {.01f, .05f, .1f, .25f, .5f}};
      }
      IM_ASSERT(false);
      return steps_for(Tool::MOVE, settings);
    }

    void space_selector(GizmoSettings& settings, Tool tool, ImVec2 size)
    {
      if (tool == Tool::SCALE)
      {
        ImGui::Dummy(size);
        const char* label = "\xee\xa7\xbe  Local";
        const auto pos    = ImGui::GetItemRectMin() + (size - ImGui::CalcTextSize(label)) * .5f;
        ImGui::GetWindowDrawList()->AddText(pos, color::MUTED, label);
        ImGui::SetItemTooltip("Scale follows local axes");
        return;
      }
      ImGui::PushStyleColor(ImGuiCol_Button, 0u);
      if (ImGui::Button(settings.local ? "\xee\xa7\xbe  Local  \xee\x97\x8f###space"
                                       : "\xee\xa2\x94  World  \xee\x97\x8f###space",
                        size))
      {
        ImGui::OpenPopup("Space");
      }
      ImGui::PopStyleColor();
      ImGui::SetItemTooltip("Transform orientation");
      ImGui::SetNextWindowPos(ImGui::GetItemRectMin() + ImVec2(0, size.y + 10));
      if (ImGui::BeginPopup("Space"))
      {
        if (ImGui::MenuItem("World", nullptr, !settings.local))
        {
          settings.local = false;
        }
        if (ImGui::MenuItem("Local", nullptr, settings.local))
        {
          settings.local = true;
        }
        ImGui::EndPopup();
      }
    }

    void snap_controls(ViewportTools& tools, float side, float step_width)
    {
      auto& settings     = tools.settings;
      const bool enabled = settings.snapping != ImGui::GetIO().KeyCtrl;
      ImGui::PushStyleColor(ImGuiCol_Button, enabled ? color::BLUE : 0u);
      if (ImGui::Button("##snap", {side, side}))
      {
        settings.snapping = !settings.snapping;
      }
      ImGui::PopStyleColor();
      ImGui::SetItemTooltip("Snapping %s  |  Hold Ctrl to invert", enabled ? "on" : "off");

      auto* draw        = ImGui::GetWindowDrawList();
      const auto center = ImGui::GetItemRectMin() + ImVec2(side * .5f, side * .56f);
      const float r     = side * .18f;
      const auto ink    = tools.style.transparent_icons && !enabled ? color::MUTED : color::TEXT;
      draw->PathLineTo(center + ImVec2(-r, -r * .65f));
      draw->PathArcTo(center, r, IM_PI, 0, 16);
      draw->PathLineTo(center + ImVec2(r, -r * .65f));
      draw->PathStroke(ink, 0, 3.f);
      for (float x : {-r, r})
      {
        draw->AddLine(center + ImVec2(x, -r * 1.5f), center + ImVec2(x, -r), ink, 3);
      }

      const auto steps = steps_for(tools.tool, settings);
      char value[32];
      char caption[64];
      steps.label(value, sizeof(value), steps.current);
      std::snprintf(caption, sizeof(caption), "%s  \xee\x97\x8f###step", value);
      ImGui::SameLine(0, 2);
      ImGui::PushStyleColor(ImGuiCol_Button, 0u);
      if (ImGui::Button(caption, {step_width, side}))
      {
        ImGui::OpenPopup("Increment");
      }
      ImGui::PopStyleColor();
      ImGui::SetItemTooltip("%s", steps.title);
      ImGui::SetNextWindowPos(ImGui::GetItemRectMin() + ImVec2(-side - 2, side + 10));
      if (ImGui::BeginPopup("Increment"))
      {
        ImGui::TextDisabled("%s", steps.title);
        ImGui::Separator();
        for (float step : steps.choices)
        {
          steps.label(value, sizeof(value), step);
          if (ImGui::MenuItem(value, nullptr, steps.current == step))
          {
            steps.current     = step;
            settings.snapping = true;
          }
        }
        ImGui::EndPopup();
      }
    }

    auto toolbars(ViewportTools& tools, ImVec2 origin, ImVec2 size) -> int
    {
      constexpr float MARGIN    = 12;
      constexpr float GAP       = 8;
      const float side          = ImGui::GetFrameHeight() + 4;
      const float short_side    = side + 12;
      const float long_side     = 3 * side + 20;
      const float space_width   = ImGui::CalcTextSize("\xee\xa2\x94  World  \xee\x97\x8f").x + 18;
      const float step_width    = ImGui::CalcTextSize("0.25 u  \xee\x97\x8f").x + 18;
      const float options_width = space_width + side + step_width + 28;
      const auto start          = origin + ImVec2(MARGIN, MARGIN);
      const float width         = size.x - 2 * MARGIN;
      const float height        = size.y - 2 * MARGIN;
      const bool rail           = height >= long_side && width >= short_side;
      const bool beside         = rail && height < short_side + GAP + long_side;
      const float inset         = beside ? short_side + GAP : 0;
      const bool options        = width >= options_width + inset && height >= short_side;
      const bool stacked        = options && width < options_width + inset + GAP + long_side;
      int action                = -1;

      if (options)
      {
        if (begin_overlay("Transform options",
                          start + ImVec2(inset, 0),
                          {options_width, short_side},
                          tools.style))
        {
          space_selector(tools.settings, tools.tool, {space_width, side});
          ImGui::SameLine(0, 6);
          const auto pos = ImGui::GetCursorScreenPos();
          ImGui::GetWindowDrawList()->AddLine(
            pos + ImVec2(0, 5), pos + ImVec2(0, side - 5), IM_COL32(255, 255, 255, 52));
          ImGui::Dummy({2, side});
          ImGui::SameLine(0, 6);
          snap_controls(tools, side, step_width);
        }
        end_overlay();
      }
      if (rail)
      {
        const auto pos = start + ImVec2(0, options && !beside ? short_side + GAP : 0);
        if (begin_overlay("Transform tools", pos, {short_side, long_side}, tools.style))
        {
          ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {4, 4});
          for (int i = 0; i < 3; ++i)
          {
            if (icon_button(ACTIONS[i].label,
                            ACTIONS[i].glyph,
                            TIPS[i],
                            tools.show_gizmo && tools.tool == static_cast<Tool>(i),
                            tools.style))
            {
              action = i;
            }
          }
          ImGui::PopStyleVar();
        }
        end_overlay();
      }
      if (width >= long_side + (rail ? short_side + GAP : 0) &&
          height >= (stacked ? 2 * short_side + GAP : short_side))
      {
        const auto pos = start + ImVec2(width - long_side, stacked ? short_side + GAP : 0);
        if (begin_overlay("Appearance", pos, {long_side, short_side}, tools.style))
        {
          const bool active[] = {
            tools.show_gizmo, tools.style.transparent, tools.style.transparent_icons};
          for (int i = 3; i < 6; ++i)
          {
            if (i > 3)
            {
              ImGui::SameLine(0, 4);
            }
            if (icon_button(
                  ACTIONS[i].label, ACTIONS[i].glyph, TIPS[i], active[i - 3], tools.style))
            {
              action = i;
            }
          }
        }
        end_overlay();
      }
      return action;
    }
  }

  auto ViewportTools::flying_backward() const -> bool
  {
    return ImGui::IsKeyDown(ImGuiKey_S) &&
           ImGui::GetKeyData(ImGuiKey_S)->DownDuration >= TAP_SECONDS;
  }

  auto ViewportTools::draw(ImVec2 origin, ImVec2 size, ImVec2 resolution) -> bool
  {
    const bool over = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(origin, origin + size);
    int action      = -1;
    if (over && !ImGui::GetIO().WantTextInput && !gizmo.active() && !ImGui::GetIO().KeyCtrl &&
        !ImGui::GetIO().KeyAlt && !ImGui::GetIO().KeySuper)
    {
      if (ImGui::IsKeyPressed(ImGuiKey_G, false))
      {
        action = 0;
      } else if (ImGui::IsKeyPressed(ImGuiKey_R, false))
      {
        action = 1;
      } else if (ImGui::IsKeyReleased(ImGuiKey_S) && !ImGui::GetIO().KeyShift &&
                 ImGui::GetKeyData(ImGuiKey_S)->DownDurationPrev < TAP_SECONDS)
      {
        action = 2;
      }
      if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
      {
        ImGui::OpenPopup("Viewport tools");
      }
    }

    const int clicked = toolbars(*this, origin, size);
    if (clicked >= 0)
    {
      action = clicked;
    }

    const float margin = 12;
    const float fps    = ImGui::GetIO().Framerate;
    char stats[80];
    std::snprintf(stats,
                  sizeof(stats),
                  "%.0f FPS     %.1f ms     %.0f x %.0f",
                  fps,
                  fps > 0 ? 1000.f / fps : 0.f,
                  resolution.x,
                  resolution.y);
    const auto text_size = ImGui::CalcTextSize(stats);
    const float footer   = text_size.y + 12;
    if (size.x > text_size.x + 48 && size.y > 4 * (ImGui::GetFrameHeight() + 4) + footer + 90)
    {
      const ImVec2 pos = {origin.x + margin, origin.y + size.y - footer - margin};
      if (begin_overlay("Statistics", pos, {text_size.x + 24, footer}, style))
      {
        ImGui::SetCursorPosX(12);
        ImGui::TextUnformatted(stats);
        ImGui::SetItemTooltip("Right-click the viewport for tools");
      }
      end_overlay();
    }
    const int choice = pie_menu("Viewport tools", ACTIONS);
    if (choice >= 0)
    {
      action = choice;
    }
    if (action >= 0 && !gizmo.active())
    {
      if (action < 3)
      {
        tool       = static_cast<Tool>(action);
        show_gizmo = true;
      } else if (action == 3)
      {
        show_gizmo = !show_gizmo;
      } else if (action == 4)
      {
        style.transparent = !style.transparent;
      } else
      {
        style.transparent_icons = !style.transparent_icons;
      }
    }
    return over && !gizmo.active() && !ImGui::GetIO().WantTextInput &&
           !ImGui::IsPopupOpen("Viewport tools") && choice < 0;
  }
}
