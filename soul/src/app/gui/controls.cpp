#include "widgets.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <vector>
#include <string_view>

#include <imgui/imgui_internal.h>

namespace soul::app::widgets
{
  auto segments(ImStrv id, std::span<const char* const> labels, int& selected, float width) -> bool
  {
    if (labels.empty())
    {
      return false;
    }
    const int before   = selected;
    const float h      = ImGui::GetFrameHeight();
    const auto start   = ImGui::GetCursorScreenPos();
    auto* draw         = ImGui::GetWindowDrawList();
    const float radius = ImGui::GetStyle().FrameRounding;
    draw->AddRectFilled(
      start, start + ImVec2(width, h), ImGui::GetColorU32(color::SURFACE), radius);
    ImGui::PushID(id);
    ImGui::BeginGroup();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, {0, 0});
    for (auto col : {ImGuiCol_Button, ImGuiCol_ButtonActive, ImGuiCol_ButtonHovered})
    {
      ImGui::PushStyleColor(col, 0u);
    }
    for (int i = 0; i < int(labels.size()); ++i)
    {
      if (i)
      {
        ImGui::SameLine(0, 0);
      }
      const float right = start.x + std::floor((i + 1) * width / labels.size());
      ImGui::PushID(i);
      if (ImGui::Button("##segment", {std::max(1.f, right - ImGui::GetCursorScreenPos().x), h}))
      {
        selected = i;
      }
      const auto min = ImGui::GetItemRectMin(), max = ImGui::GetItemRectMax();
      const bool hot =
        ImGui::IsItemHovered() || (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible);
      if (selected == i || hot)
      {
        draw->AddRectFilled(min + ImVec2(2, 2),
                            max - ImVec2(2, 2),
                            ImGui::GetColorU32(selected == i ? color::BLUE : color::LINE),
                            radius - 1);
      }
      const auto size = ImGui::CalcTextSize(labels[i]);
      draw->PushClipRect(min, max, true);
      draw->AddText((min + max - size) * .5f,
                    ImGui::GetColorU32(selected == i || hot ? color::TEXT : color::MUTED),
                    labels[i]);
      draw->PopClipRect();
      if (size.x > max.x - min.x - 4)
      {
        ImGui::SetItemTooltip("%s", labels[i]);
      }
      ImGui::PopID();
    }
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar();
    ImGui::EndGroup();
    ImGui::PopID();
    return before != selected;
  }

  auto SearchPicker::draw(ImStrv label, std::span<const Choice> options, int& selected) -> bool
  {
    const auto* current =
      selected >= 0 && selected < int(options.size()) ? &options[selected] : nullptr;
    if (!begin_dropdown(label, current ? current->label : ImStrv{}, 9.f, current))
    {
      return false;
    }
    const bool changed = search_results(*this, options, selected);
    end_dropdown();
    return changed;
  }

  auto search_results(SearchState& state, std::span<const Choice> options, int& selected) -> bool
  {
    auto& [query, cursor] = state;
    const int before      = selected;
    const bool appearing  = ImGui::IsWindowAppearing();
    if (appearing)
    {
      query[0] = 0;
      cursor   = std::max(selected, 0);
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(-1);
    const bool edited =
      ImGui::InputTextWithHint("##search", "\xee\xa2\xb6  Search", query, sizeof(query));
    if (edited)
    {
      cursor = 0;
    }
    std::vector<int> matches;
    const std::string_view needle(query);
    for (int i = 0; i < int(options.size()); ++i)
    {
      const auto name = options[i].label;
      if (needle.empty() || std::search(name.Begin,
                                        name.End,
                                        needle.begin(),
                                        needle.end(),
                                        [](unsigned char a, unsigned char b)
                                        {
                                          return std::tolower(a) == std::tolower(b);
                                        }) != name.End)
      {
        matches.push_back(i);
      }
    }
    const int move =
      int(ImGui::IsKeyPressed(ImGuiKey_DownArrow)) - int(ImGui::IsKeyPressed(ImGuiKey_UpArrow));
    cursor            = std::clamp(cursor + move, 0, std::max(0, int(matches.size()) - 1));
    const float pitch = ImGui::GetFrameHeightWithSpacing();
    const bool enter  = ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                        ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
    if (ImGui::BeginChild("##choices", {0, pitch * std::clamp(int(matches.size()), 1, 6)}))
    {
      if (matches.empty())
      {
        ImGui::TextDisabled("No matches");
      }
      ImGuiListClipper clip;
      clip.Begin(int(matches.size()), pitch);
      if (!matches.empty() && (appearing || edited || move || enter))
      {
        clip.IncludeItemByIndex(cursor);
      }
      while (clip.Step())
      {
        for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i)
        {
          const int index = matches[i];
          ImGui::PushID(index);
          const auto& item = options[index];
          if (dropdown_option(item.label, index == selected, &item, i == cursor) ||
              (enter && i == cursor))
          {
            selected = index;
            ImGui::CloseCurrentPopup();
          }
          if (i == cursor && (appearing || edited || move))
          {
            ImGui::SetScrollHereY(.4f);
          }
          ImGui::PopID();
        }
      }
    }
    ImGui::EndChild();
    return selected != before;
  }

  void timing_bars(std::span<const PassTiming> passes)
  {
    float peak = 0;
    for (const auto& pass : passes)
    {
      if (std::isfinite(pass.milliseconds))
      {
        peak = std::max(peak, pass.milliseconds);
      }
    }
    if (passes.empty())
    {
      ImGui::TextDisabled("Waiting for GPU timestamps");
    }
    for (const auto& [title, ms] : passes)
    {
      const ImStrv name =
        title.empty() ? ImStrv("") : ImStrv(title.data(), title.data() + title.size());
      const float w = std::max(1.f, ImGui::GetContentRegionAvail().x);
      const float h = ImGui::GetTextLineHeight();
      const auto p  = ImGui::GetCursorScreenPos();
      ImGui::Dummy({w, h + 7});
      if (!ImGui::IsItemVisible())
      {
        continue;
      }
      char text[48];
      const bool valid = std::isfinite(ms) && ms >= 0;
      if (valid)
      {
        std::snprintf(text, sizeof(text), "%.3f ms", ms);
      } else
      {
        std::snprintf(text, sizeof(text), "N/A");
      }
      auto* draw    = ImGui::GetWindowDrawList();
      const float x = p.x + w - ImGui::CalcTextSize(text).x;
      if (x > p.x + 8)
      {
        ImGui::RenderTextEllipsis(draw, p, {x - 8, p.y + h}, x - 8, x - 8, name, nullptr);
      }
      draw->AddText({std::max(x, p.x), p.y}, ImGui::GetColorU32(color::MUTED), text);
      const auto bar = p + ImVec2(0, h + 3);
      draw->AddRectFilled(bar, bar + ImVec2(w, 4), ImGui::GetColorU32(color::LINE), 2);
      if (valid && ms > 0)
      {
        draw->AddRectFilled(bar,
                            bar + ImVec2(w * (ms / peak), 4),
                            ImGui::GetColorU32(ms == peak ? color::AXIS[2] : color::BLUE),
                            2);
      }
      ImGui::SetItemTooltip("%.*s\n%s", name.length(), name.Begin, text);
    }
  }
}
