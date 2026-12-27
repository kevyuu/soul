#include "widgets.h"
#include "coordinates.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include <numbers>
#include <type_traits>

#include <imgui/imgui_internal.h>

namespace soul::app::widgets
{
  namespace
  {
    void chevron(ImDrawList* draw, ImVec2 center, ImGuiDir direction, ImU32 ink)
    {
      const float r    = ImGui::GetFontSize() * .23f;
      const bool right = direction == ImGuiDir_Right;
      const ImVec2 tip =
        right ? ImVec2(r * .5f, 0) : ImVec2(0, direction == ImGuiDir_Up ? -r * .5f : r * .5f);
      const ImVec2 side = right ? ImVec2(0, r) : ImVec2(r, 0);
      draw->PathLineTo(center - tip - side);
      draw->PathLineTo(center + tip);
      draw->PathLineTo(center - tip + side);
      draw->PathStroke(ink, 0, 1.7f);
    }

    template <class T>
    auto expression(const char* text, T& result) -> bool
    {
      const char* end = text + std::strlen(text);
      double sum = 0, term = 0;
      char op = '+';
      for (;;)
      {
        while (*text == ' ')
        {
          ++text;
        }
        if (*text == '+')
        {
          ++text;
        }
        double n;
        auto [next, ec] = std::from_chars(text, end, n);
        if (ec != std::errc{} || !std::isfinite(n))
        {
          return false;
        }
        switch (op)
        {
        case '+':
          sum += term;
          term = n;
          break;
        case '-':
          sum += term;
          term = -n;
          break;
        case '*': term *= n; break;
        case '/':
          if (n == 0)
          {
            return false;
          }
          term /= n;
          break;
        default: return false;
        }
        text = next;
        while (*text == ' ')
        {
          ++text;
        }
        if (text == end)
        {
          break;
        }
        op = *text++;
      }
      const double v = sum + term;
      if (!std::isfinite(v) || v < std::numeric_limits<T>::lowest() ||
          v > std::numeric_limits<T>::max())
      {
        return false;
      }
      if constexpr (std::is_integral_v<T>)
      {
        if (std::trunc(v) != v)
        {
          return false;
        }
      }
      result = static_cast<T>(v);
      return true;
    }

    template <class T>
    auto initial_value(T value) -> T
    {
      auto* storage  = ImGui::GetStateStorage();
      const auto key = ImGui::GetID("initial");
      return std::bit_cast<T>(*storage->GetIntRef(key, std::bit_cast<int>(value)));
    }

    template <class T>
    auto numeric_label(ImStrv label, T& value) -> float
    {
      const T initial   = initial_value(value);
      const float width = property_label(label);
      if (initial == value)
      {
        return width;
      }

      const auto field = ImGui::GetCursorPos();
      const float side = ImGui::GetFrameHeight();
      const bool space = ImGui::GetItemRectMax().x + side + 4 <= ImGui::GetCursorScreenPos().x;
      bool reset       = ImGui::IsItemClicked(ImGuiMouseButton_Right);
      if (space)
      {
        ImGui::SameLine(0, 0);
        ImGui::SetCursorPosX(field.x - side - 2);
        ImGui::PushStyleColor(ImGuiCol_Button, 0u);
        ImGui::PushStyleColor(ImGuiCol_Text, color::AXIS[2]);
        reset |= icon_button("\xee\x97\x95", side);
        ImGui::PopStyleColor(2);
        ImGui::SameLine();
        ImGui::SetCursorPos(field);
        ImGui::SetNextItemWidth(width);
      } else
      {
        auto p = ImGui::GetItemRectMin();
        ImGui::GetWindowDrawList()->AddCircleFilled(
          {p.x - 6, p.y + ImGui::GetFontSize() * .5f}, 2, ImGui::GetColorU32(color::AXIS[2]));
      }
      ImGui::SetItemTooltip(
        "%s to reset to %.7g", space ? "Click" : "Right-click label", double(initial));
      if (reset)
      {
        value = initial;
      }
      return width;
    }

    template <class T>
    void number(T& value, const char* format, float step)
    {
      char buf[96];
      std::snprintf(buf, sizeof(buf), format, value);
      const bool typed =
        ImGui::InputText("##number", buf, sizeof(buf), ImGuiInputTextFlags_AutoSelectAll);
      auto* storage    = ImGui::GetStateStorage();
      const auto drag  = ImGui::GetID("scrub");
      const auto start = ImGui::GetID("origin");
      if (ImGui::IsItemActivated() || ImGui::IsItemClicked())
      {
        storage->SetBool(drag, ImGui::IsMouseClicked(0));
        storage->SetInt(start, std::bit_cast<int>(value));
      }
      if (ImGui::IsItemActive() && storage->GetBool(drag))
      {
        if (ImGui::IsMouseDragging(0))
        {
          const T base = std::bit_cast<T>(storage->GetInt(start));
          const double delta =
            ImGui::GetMouseDragDelta().x * step * (ImGui::GetIO().KeyShift ? .1 : 1.);
          const double v = double(base) + (std::is_integral_v<T> ? std::round(delta) : delta);
          if (v >= std::numeric_limits<T>::lowest() && v <= std::numeric_limits<T>::max())
          {
            value = static_cast<T>(v);
          }
          ImGui::GetInputTextState(ImGui::GetItemID())->ReloadUserBufAndSelectAll();
          ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
          return;
        }
        if (!ImGui::IsMouseDown(0))
        {
          storage->SetBool(drag, false);
        }
      }
      if (ImGui::IsItemDeactivated() && ImGui::IsKeyPressed(ImGuiKey_Escape))
      {
        value = std::bit_cast<T>(storage->GetInt(start));
      } else if (typed && !expression(buf, value))
      {
        value = std::bit_cast<T>(storage->GetInt(start));
        if (ImGui::IsItemActive())
        {
          ImGui::SetTooltip("Enter a valid number or expression");
        }
      }
      if (!ImGui::IsItemActive() && ImGui::IsItemHovered())
      {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        ImGui::SetItemTooltip(
          "Drag to adjust / Shift for precision\nClick to type a value or expression (1/3)");
      }
    }

    template <class T>
    auto vector_property(ImStrv label, std::span<T, 3> value) -> bool
    {
      ImGui::PushID(label);
      ImGui::BeginGroup();
      const float width = property_label(label, 15.f);
      const float gap   = ImGui::GetStyle().ItemSpacing.x;
      const bool stack  = width < 14.f * ImGui::GetFontSize() + 2 * gap;
      const float field = stack ? width : std::floor((width - 2 * gap) / 3);
      bool changed      = false;
      for (int i = 0; i < 3; ++i)
      {
        if (i && !stack)
        {
          ImGui::SameLine();
        }
        ImGui::PushID(i);
        const T before  = value[i];
        const T initial = initial_value(before);
        if (axis_button(i, field, false))
        {
          value[i] = initial;
        }
        ImGui::PushStyleColor(ImGuiCol_FrameBg, 0u);
        if constexpr (std::is_integral_v<T>)
        {
          number(value[i], "%d", .2f);
        } else
        {
          number(value[i], "%.3f", .01f);
        }
        ImGui::PopStyleColor();
        changed |= value[i] != before;
        ImGui::PopID();
      }
      ImGui::EndGroup();
      ImGui::PopID();
      return changed;
    }

    template <class T>
    void slider_track(T& value, T low, T high, const char* format, float width)
    {
      ImGui::PushStyleColor(ImGuiCol_FrameBg, 0u);
      ImGui::PushStyleColor(ImGuiCol_FrameBgActive, 0u);
      ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, 0u);
      ImGui::PushStyleColor(ImGuiCol_SliderGrab, 0u);
      ImGui::PushStyleColor(ImGuiCol_SliderGrabActive, 0u);
      ImGui::PushStyleColor(ImGuiCol_Text, 0u);
      ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, ImGui::GetStyle().FramePadding.y});
      ImGui::SetNextItemWidth(width);
      if constexpr (std::is_same_v<T, int>)
      {
        ImGui::SliderInt("##track", &value, low, high, "%d", ImGuiSliderFlags_NoInput);
      } else
      {
        ImGui::SliderFloat("##track", &value, low, high, format, ImGuiSliderFlags_NoInput);
      }
      ImGui::PopStyleVar();
      ImGui::PopStyleColor(6);

      const auto min = ImGui::GetItemRectMin();
      const float y  = min.y + ImGui::GetItemRectSize().y * .5f;
      float grab     = ImGui::GetStyle().GrabMinSize;
      if constexpr (std::is_same_v<T, int>)
      {
        grab = std::max(grab, (width - 4.f) / (float(high) - low + 1.f));
      }
      const float pad = std::min(width * .5f, 2 + grab * .5f);
      const float x =
        min.x + pad +
        (width - 2 * pad) * std::clamp((float(value) - low) / (float(high) - low), 0.f, 1.f);
      const bool hot = ImGui::IsItemActive() || ImGui::IsItemHovered();
      auto* draw     = ImGui::GetWindowDrawList();
      draw->AddRectFilled(
        {min.x, y - 2}, {min.x + width, y + 2}, ImGui::GetColorU32(color::LINE), 2);
      draw->AddRectFilled({min.x, y - 2}, {x, y + 2}, ImGui::GetColorU32(color::BLUE), 2);
      draw->AddCircleFilled(
        {x, y},
        hot ? 7.f : 6.f,
        ImGui::GetColorU32(hot ? ImGuiCol_SliderGrabActive : ImGuiCol_SliderGrab));
      draw->AddCircleFilled({x, y}, 2.5f, ImGui::GetColorU32(color::TEXT));
    }

    template <class T>
    auto range_row(ImStrv label, T& value, T low, T high, const char* format) -> bool
    {
      const T before = value;
      ImGui::PushID(label);
      ImGui::BeginGroup();
      const float width = numeric_label(label, value);
      const float field =
        std::min(width, ImGui::GetFontSize() * (std::is_same_v<T, int> ? 3.f : 4.5f));
      const float track = width - field - ImGui::GetStyle().ItemSpacing.x;
      ImGui::BeginDisabled(high <= low);
      bool track_active = false;
      if (track >= ImGui::GetFontSize() * 2 && high > low)
      {
        slider_track(value, low, high, format, track);
        track_active = ImGui::IsItemActive();
        ImGui::SameLine();
        ImGui::SetNextItemWidth(field);
      } else
      {
        ImGui::SetNextItemWidth(width);
      }
      T input = value;
      number(input, format, std::is_integral_v<T> ? .2f : (high - low) / 300.f);
      if (high > low)
      {
        value = std::clamp(!track_active && before == value ? input : value, low, high);
      } else
      {
        value = before;
      }
      ImGui::EndDisabled();
      ImGui::EndGroup();
      ImGui::PopID();
      return before != value;
    }
  }

  void apply_theme()
  {
    auto& style = ImGui::GetStyle();
    ImGui::StyleColorsDark(&style);
    style.WindowPadding            = {14, 12};
    style.FramePadding             = {9, 5};
    style.ItemSpacing              = {7, 7};
    style.ItemInnerSpacing         = {6, 5};
    style.WindowRounding           = 8;
    style.FrameRounding            = 5;
    style.GrabRounding             = 5;
    style.PopupRounding            = 8;
    style.ChildRounding            = 9;
    style.TabRounding              = 4;
    style.TabBarBorderSize         = 1;
    style.TabBarOverlineSize       = 2;
    style.DockingSeparatorSize     = 3;
    style.ScrollbarSize            = 11;
    style.WindowMenuButtonPosition = ImGuiDir_Right;

    auto* c                  = style.Colors;
    const auto rgba          = ImGui::ColorConvertU32ToFloat4;
    const auto base          = rgba(IM_COL32(16, 18, 23, 255));
    const auto hover         = rgba(IM_COL32(54, 64, 82, 255));
    const auto selection     = rgba(IM_COL32(36, 64, 108, 255));
    c[ImGuiCol_Text]         = rgba(color::TEXT);
    c[ImGuiCol_TextDisabled] = rgba(color::MUTED);
    c[ImGuiCol_WindowBg] = c[ImGuiCol_PopupBg] = rgba(color::PANEL);
    c[ImGuiCol_DockingEmptyBg] = c[ImGuiCol_MenuBarBg] = base;
    c[ImGuiCol_TitleBg] = c[ImGuiCol_TitleBgActive] = c[ImGuiCol_TitleBgCollapsed] = base;
    c[ImGuiCol_Border] = c[ImGuiCol_Separator] = rgba(color::LINE);
    c[ImGuiCol_Tab] = c[ImGuiCol_TabDimmed] = base;
    c[ImGuiCol_TabSelected] = c[ImGuiCol_TabDimmedSelected] = rgba(color::PANEL);
    c[ImGuiCol_TabSelectedOverline]                         = rgba(color::BLUE);
    c[ImGuiCol_TabDimmedSelectedOverline]                   = rgba(color::LINE);
    c[ImGuiCol_FrameBg] = c[ImGuiCol_Header] = c[ImGuiCol_Button] = rgba(color::SURFACE);
    c[ImGuiCol_ButtonHovered] = c[ImGuiCol_TabHovered] = c[ImGuiCol_FrameBgHovered] = hover;
    c[ImGuiCol_HeaderHovered] = c[ImGuiCol_HeaderActive] = c[ImGuiCol_FrameBgActive] = selection;
    c[ImGuiCol_ButtonActive] = c[ImGuiCol_SliderGrab] = c[ImGuiCol_SeparatorActive] =
      rgba(color::BLUE);
    c[ImGuiCol_CheckMark] = c[ImGuiCol_SliderGrabActive] = c[ImGuiCol_NavHighlight] =
      rgba(color::AXIS[2]);
    c[ImGuiCol_DockingPreview] = rgba(IM_COL32(48, 116, 241, 125));
    c[ImGuiCol_ModalWindowDimBg] = rgba(IM_COL32(5, 7, 12, 165));
  }

  auto section(ImStrv label, ImStrv glyph, SectionState initial) -> bool
  {
    const auto& style = ImGui::GetStyle();
    const float em    = ImGui::GetFontSize();
    const bool empty  = initial == SectionState::EMPTY;
    ImGui::BeginDisabled(empty);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        {style.FramePadding.x, style.FramePadding.y + 2});
    for (auto c : {ImGuiCol_Header, ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive, ImGuiCol_Text})
    {
      ImGui::PushStyleColor(c, 0u);
    }
    const auto flags = empty                               ? ImGuiTreeNodeFlags_Leaf
                       : initial == SectionState::EXPANDED ? ImGuiTreeNodeFlags_DefaultOpen
                                                           : 0;
    const bool open  = ImGui::CollapsingHeader(label, flags) && !empty;
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar();
    ImGui::EndDisabled();
    if (!ImGui::IsItemVisible())
    {
      return open;
    }

    const auto min      = ImGui::GetItemRectMin();
    const auto max      = ImGui::GetItemRectMax();
    const bool hot      = !empty && (ImGui::IsItemHovered() || ImGui::IsItemActive());
    const float cy      = (min.y + max.y) * .5f;
    const float padding = style.FramePadding.x;
    auto* draw          = ImGui::GetWindowDrawList();
    const auto fill     = empty  ? color::PANEL
                          : open ? IM_COL32(34, 45, 64, 255)
                                 : IM_COL32(33, 36, 44, 255);
    const auto edge     = open ? IM_COL32(52, 74, 107, 255) : color::LINE;
    draw->AddRectFilled(min,
                        max,
                        hot ? ImGui::GetColorU32(ImGuiCol_FrameBgHovered)
                            : ImGui::GetColorU32(fill),
                        style.FrameRounding);
    draw->AddRect(min, max, ImGui::GetColorU32(edge), style.FrameRounding);
    const auto detail = ImGui::GetColorU32(open  ? color::AXIS[2]
                                           : hot ? color::TEXT
                                                 : color::MUTED);
    ImVec2 pos(min.x + padding, cy - em * .5f);
    const float end = max.x - padding;
    float right     = end - 1.5f * em;
    if (empty)
    {
      const float width = ImGui::CalcTextSize("Empty").x;
      if (end - pos.x > width + 2 * em)
      {
        draw->AddText({end - width, pos.y}, detail, "Empty");
        right = end - width - em;
      } else
      {
        draw->AddLine({end - em * .6f, cy}, {end, cy}, detail, 1.5f);
      }
    } else
    {
      chevron(draw, {end - em * .5f, cy}, open ? ImGuiDir_Down : ImGuiDir_Right, detail);
    }
    if (!glyph.empty() && right - pos.x > em * 3)
    {
      draw->AddText(pos, detail, glyph);
      pos.x += em + style.ItemSpacing.x;
    }
    const ImStrv title(label.Begin, ImGui::FindRenderedTextEnd(label));
    if (right > pos.x)
    {
      ImGui::PushStyleColor(ImGuiCol_Text, empty ? color::MUTED : color::TEXT);
      ImGui::RenderTextEllipsis(draw, pos, {right, max.y}, right, right, title, nullptr);
      ImGui::PopStyleColor();
    }
    if (hot && ImGui::CalcTextSize(title).x > right - pos.x)
    {
      ImGui::SetItemTooltip("%.*s", int(title.End - title.Begin), title.Begin);
    }
    return open;
  }

  auto property_label(ImStrv label, float min_field_em) -> float
  {
    const float width       = std::max(1.f, ImGui::GetContentRegionAvail().x);
    const float em          = ImGui::GetFontSize();
    const float start       = ImGui::GetCursorPosX();
    const float column      = std::floor(std::min(12.f * em, width * .47f));
    const bool stack        = width - column < min_field_em * em;
    constexpr char suffix[] = "##";
    const char* end         = std::search(label.Begin, label.End, suffix, suffix + 2);
    if (!stack)
    {
      ImGui::AlignTextToFramePadding();
    }
    ImGui::PushTextWrapPos(start + (stack ? width : column - ImGui::GetStyle().ItemSpacing.x));
    ImGui::PushStyleColor(ImGuiCol_Text, IM_COL32(202, 209, 222, 255));
    ImGui::TextUnformatted(ImStrv(label.Begin, end));
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    if (!stack)
    {
      ImGui::SameLine();
      ImGui::SetCursorPosX(start + column);
    }
    const float field = stack ? width : width - column;
    ImGui::SetNextItemWidth(field);
    return field;
  }

  void draw_field_chevron(ImDrawList* draw, ImVec2 end, bool open, bool hovered)
  {
    const auto ink = open ? color::AXIS[2] : hovered ? color::TEXT : color::MUTED;
    const ImVec2 center(end.x - ImGui::GetStyle().FramePadding.x - ImGui::GetFontSize() * .5f,
                        end.y - ImGui::GetFrameHeight() * .5f);
    chevron(draw, center, open ? ImGuiDir_Up : ImGuiDir_Down, ImGui::GetColorU32(ink));
  }

  namespace
  {
    auto thumbnail(ImDrawList* draw, ImVec2 pos, float size, const Choice* choice) -> float
    {
      if (!choice || (!choice->sphere && choice->texture == ImTextureID{}))
      {
        return 0;
      }
      const auto end    = pos + ImVec2(size, size);
      const float r     = size * .5f;
      const auto center = pos + ImVec2(r, r);
      if (choice->sphere)
      {
        draw->AddCircleFilled(center, r, choice->tint);
      }
      if (choice->texture != ImTextureID{})
      {
        draw->AddImageRounded(
          choice->texture, pos, end, {0, 0}, {1, 1}, choice->tint, choice->sphere ? r : 3.f);
      }
      if (choice->sphere)
      {
        for (int i = 0; i < 8; ++i)
        {
          const float a = float(i) / 8;
          draw->PathArcTo(center, r * (.95f - a * .35f), -.3f + a, 2.35f - a, 16);
          draw->PathStroke(IM_COL32(0, 0, 0, int(124 * (1 - a))), 0, std::max(1.f, r * .055f));
        }
        draw->AddCircleFilled(
          center - ImVec2(.32f, .42f) * r, r * .28f, IM_COL32(255, 255, 255, 67));
        draw->AddCircleFilled(
          center - ImVec2(.34f, .45f) * r, r * .14f, IM_COL32(255, 255, 255, 167));
      }
      return size + 6;
    }

    void preview_tooltip(const Choice& choice)
    {
      if (!ImGui::BeginItemTooltip())
      {
        return;
      }
      Choice preview   = choice;
      const float side = 9 * ImGui::GetFontSize();
      if (!choice.sphere && !ImGui::GetIO().WantTextInput)
      {
        if (ImGui::IsKeyDown(ImGuiKey_R))
        {
          preview.tint = IM_COL32(255, 0, 0, 255);
        }
        if (ImGui::IsKeyDown(ImGuiKey_G))
        {
          preview.tint = IM_COL32(0, 255, 0, 255);
        }
        if (ImGui::IsKeyDown(ImGuiKey_B))
        {
          preview.tint = IM_COL32(0, 0, 255, 255);
        }
      }
      thumbnail(ImGui::GetWindowDrawList(), ImGui::GetCursorScreenPos(), side, &preview);
      ImGui::Dummy({side, side});
      ImGui::TextUnformatted(choice.label);
      if (!choice.sphere && !ImGui::GetIO().WantTextInput)
      {
        ImGui::TextDisabled("Hold R, G or B to isolate");
      }
      ImGui::EndTooltip();
    }
  }

  auto begin_dropdown(ImStrv label, ImStrv preview, float min_field_em, const Choice* choice)
    -> bool
  {
    const float width = property_label(label, min_field_em);
    const float h     = ImGui::GetFrameHeight();
    const auto& style = ImGui::GetStyle();
    auto* draw        = ImGui::GetWindowDrawList();
    const auto pos    = ImGui::GetCursorScreenPos();
    const auto end    = pos + ImVec2(width, h);
    ImGui::PushID(label);
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, 8 * (h + 2) + 10});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {6, 6});
    const bool open = ImGui::BeginCombo("##dropdown", {}, ImGuiComboFlags_NoArrowButton);
    ImGui::PopStyleVar();

    if (open || ImGui::IsItemVisible())
    {
      const bool hot = !open && ImGui::IsItemHovered();
      const float em = ImGui::GetFontSize();
      auto start     = pos + style.FramePadding;
      if (width > h * 2)
      {
        start.x += thumbnail(draw, {start.x, pos.y + 3}, h - 6, choice);
      }
      const float right = end.x - style.FramePadding.x - em * 1.5f;
      if (open)
      {
        draw->AddRect(pos, end, ImGui::GetColorU32(color::BLUE), style.FrameRounding);
      }
      if (width > style.FramePadding.x + em)
      {
        draw_field_chevron(draw, end, open, hot);
      }
      const ImStrv text = preview.empty() ? ImStrv("Select...") : preview;
      if (right > start.x)
      {
        ImGui::PushStyleColor(ImGuiCol_Text, preview.empty() ? color::MUTED : color::TEXT);
        ImGui::RenderTextEllipsis(draw, start, {right, end.y}, right, right, text, nullptr);
        ImGui::PopStyleColor();
      }
      if (hot && choice && (choice->sphere || choice->texture != ImTextureID{}))
      {
        preview_tooltip(*choice);
      } else if (hot && ImGui::CalcTextSize(text).x > right - start.x)
      {
        ImGui::SetItemTooltip("%.*s", int(text.length()), text.Begin);
      }
    }
    if (!open)
    {
      ImGui::PopID();
      return false;
    }
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {0, 2});
    return true;
  }

  auto dropdown_option(ImStrv label, bool selected, const Choice* choice, bool highlighted) -> bool
  {
    const auto& style = ImGui::GetStyle();
    const float h     = ImGui::GetFrameHeight();
    const float em    = ImGui::GetFontSize();
    for (auto c : {ImGuiCol_HeaderHovered, ImGuiCol_HeaderActive, ImGuiCol_Text})
    {
      ImGui::PushStyleColor(c, 0u);
    }
    const bool clicked = ImGui::Selectable(label,
                                           false,
                                           ImGuiSelectableFlags_NoPadWithHalfSpacing,
                                           {std::max(1.f, ImGui::GetContentRegionAvail().x), h});
    ImGui::PopStyleColor(3);
    if (selected && !choice)
    {
      ImGui::SetItemDefaultFocus();
    }
    if (!ImGui::IsItemVisible())
    {
      return clicked;
    }
    auto* draw     = ImGui::GetWindowDrawList();
    const auto min = ImGui::GetItemRectMin();
    const auto max = ImGui::GetItemRectMax();
    const bool hot =
      ImGui::IsItemHovered() || (ImGui::GetIO().NavVisible && ImGui::IsItemFocused());
    if (selected || hot || highlighted)
    {
      draw->AddRectFilled(
        min,
        max,
        ImGui::GetColorU32(selected ? ImGuiCol_HeaderActive : ImGuiCol_FrameBgHovered),
        style.FrameRounding);
    }
    auto start = min + style.FramePadding;
    if (max.x - min.x > h * 2)
    {
      start.x += thumbnail(draw, {start.x, min.y + 3}, h - 6, choice);
    }
    const float right = max.x - style.FramePadding.x - em * 1.25f;
    if (right > start.x)
    {
      ImGui::RenderTextEllipsis(draw, start, {right, max.y}, right, right, label, nullptr);
    }
    if (selected && right >= min.x)
    {
      ImGui::RenderCheckMark(draw,
                             {right + .4f * em, min.y + (h - em * .8f) * .5f},
                             ImGui::GetColorU32(color::AXIS[2]),
                             em * .8f);
    }
    if (hot && choice && (choice->sphere || choice->texture != ImTextureID{}))
    {
      preview_tooltip(*choice);
    } else if (hot && ImGui::CalcTextSize(label).x > right - start.x)
    {
      ImGui::SetItemTooltip("%.*s", int(label.length()), label.Begin);
    }
    return clicked;
  }

  void end_dropdown()
  {
    ImGui::PopStyleVar();
    ImGui::EndCombo();
    ImGui::PopID();
  }

  auto property(ImStrv label, float& value) -> bool
  {
    ImGui::PushID(label);
    const float before = value;
    numeric_label(label, value);
    float input = value;
    number(input, "%.3f", .01f);
    if (before == value)
    {
      value = input;
    }
    ImGui::PopID();
    return value != before;
  }

  auto property(ImStrv label, int& value) -> bool
  {
    ImGui::PushID(label);
    const int before   = value;
    const float width  = numeric_label(label, value);
    const float side   = ImGui::GetFrameHeight();
    const float gap    = ImGui::GetStyle().ItemInnerSpacing.x;
    const bool buttons = width > 3 * side + 2 * gap;
    if (buttons)
    {
      ImGui::SetNextItemWidth(width - 2 * (side + gap));
    }
    int input = value;
    number(input, "%d", .2f);
    if (before == value)
    {
      value = input;
    }
    if (buttons)
    {
      const int step = ImGui::GetIO().KeyCtrl ? 100 : 1;
      ImGui::SameLine(0, gap);
      if (icon_button("-", side) && value >= std::numeric_limits<int>::min() + step)
      {
        value -= step;
      }
      ImGui::SameLine(0, gap);
      if (icon_button("+", side) && value <= std::numeric_limits<int>::max() - step)
      {
        value += step;
      }
    }
    ImGui::PopID();
    return before != value;
  }

  auto property(ImStrv label, bool& value) -> bool
  {
    ImGui::PushID(label);
    property_label(label);
    const bool label_clicked = ImGui::IsItemClicked();
    if (label_clicked)
    {
      value = !value;
    }
    const bool changed = ImGui::Checkbox("##value", &value);
    ImGui::PopID();
    return label_clicked || changed;
  }

  auto property(ImStrv label, std::span<int, 3> value) -> bool
  {
    return vector_property(label, value);
  }

  auto property(ImStrv label, std::span<float, 3> value) -> bool
  {
    return vector_property(label, value);
  }

  void property_text(ImStrv label, ImStrv value)
  {
    property_label(label);
    ImGui::AlignTextToFramePadding();
    ImGui::PushTextWrapPos(0);
    ImGui::TextUnformatted(value);
    ImGui::PopTextWrapPos();
  }

  auto property_range(ImStrv label, int& value, int low, int high) -> bool
  {
    return range_row(label, value, low, high, "%d");
  }

  auto property_range(ImStrv label, float& value, float low, float high, const char* format) -> bool
  {
    return range_row(label, value, low, high, format);
  }

  auto slider(ImStrv label, float& value, float low, float high, const char* format) -> bool
  {
    IM_ASSERT(low < high);
    return range_row(label, value, low, high, format);
  }

  auto icon_button(ImStrv glyph, float side) -> bool
  {
    const float inset = std::max(0.f, (side - ImGui::GetFontSize()) * .5f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        {0, std::min(inset, ImGui::GetStyle().FramePadding.y)});
    const bool clicked = ImGui::Button(glyph, {side, side});
    ImGui::PopStyleVar();
    return clicked;
  }

  auto pie_menu(ImStrv id, std::span<const PieItem> items) -> int
  {
    if (!ImGui::IsPopupOpen(id))
    {
      return -1;
    }
    const float font   = ImGui::GetFontSize();
    const auto* vp     = ImGui::GetWindowViewport();
    const float radius = std::min(7.5f * font, .46f * std::min(vp->WorkSize.x, vp->WorkSize.y));
    const float inner  = radius * .28f;
    const float extent = radius + 4;
    const auto mouse   = ImGui::GetMousePos();
    ImGui::SetNextWindowSize({2 * extent, 2 * extent});
    ImGui::SetNextWindowPos(
      {vp->WorkPos.x + std::clamp(mouse.x - vp->WorkPos.x - extent,
                                  0.f,
                                  std::max(0.f, vp->WorkSize.x - 2 * extent)),
       vp->WorkPos.y + std::clamp(mouse.y - vp->WorkPos.y - extent,
                                  0.f,
                                  std::max(0.f, vp->WorkSize.y - 2 * extent))},
      ImGuiCond_Appearing);
    if (!ImGui::BeginPopup(id,
                           ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings))
    {
      return -1;
    }
    if (items.size() < 2 || radius < 3 * font)
    {
      ImGui::CloseCurrentPopup();
      ImGui::EndPopup();
      return -1;
    }
    const auto anchor   = ImGui::GetMousePosOnOpeningCurrentPopup();
    const auto pos      = ImGui::GetWindowPos();
    const ImVec2 center = {pos.x + extent, pos.y + extent};
    const float dx      = mouse.x - center.x;
    const float dy      = mouse.y - center.y;
    const float length  = std::hypot(dx, dy);
    constexpr float PI  = std::numbers::pi_v<float>;
    const int count     = static_cast<int>(items.size());
    const float step    = 2 * PI / count;
    const int sector  = static_cast<int>((std::atan2(dx, -dy) + 2 * PI + step / 2) / step) % count;
    const int hovered = length >= inner && length <= radius && items[sector].enabled ? sector : -1;
    auto* draw        = ImGui::GetWindowDrawList();
    const auto text   = [&](ImVec2 point, const char* str, ImU32 col)
    {
      const auto size = ImGui::CalcTextSize(str);
      draw->AddText({point.x - size.x / 2, point.y - size.y / 2}, col, str);
    };
    draw->AddCircleFilled(center, radius + 3, IM_COL32(8, 10, 15, 180));
    draw->AddCircleFilled(center, inner - 3, color::PANEL);
    text(center, "Esc", color::MUTED);
    for (int i = 0; i < count; ++i)
    {
      const float angle = i * step - PI / 2;
      const float a     = angle - step / 2 + .012f;
      const float b     = angle + step / 2 - .012f;
      draw->PathArcTo(center, radius, a, b, 24);
      draw->PathArcTo(center, inner, b, a, 12);
      draw->PathFillConcave(i == hovered ? color::BLUE : color::SURFACE);
      ImVec2 point   = {center.x + .64f * radius * std::cos(angle),
                        center.y + .64f * radius * std::sin(angle)};
      const auto ink = items[i].enabled ? color::TEXT : color::MUTED;
      if (*items[i].glyph)
      {
        text({point.x, point.y - font * .65f}, items[i].glyph, ink);
        point.y += font * .6f;
      }
      text(point, items[i].label, ink);
    }
    int result = -1;
    const bool release =
      ImGui::IsMouseReleased(ImGuiMouseButton_Right) &&
      std::hypot(mouse.x - anchor.x, mouse.y - anchor.y) >= ImGui::GetIO().MouseDragThreshold;
    if (release || ImGui::IsMouseClicked(ImGuiMouseButton_Left))
    {
      result = hovered;
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return result;
  }
}
