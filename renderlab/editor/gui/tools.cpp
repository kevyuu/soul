#include "tools.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include "widgets.h"

namespace renderlab::gui
{
  auto Palette::results(std::span<const Command> actions, const char* query) const
    -> std::vector<int>
  {
    std::vector<std::pair<int, int>> matches;
    for (int i = 0; i < int(actions.size()); ++i)
    {
      const auto& item = actions[i];
      int score        = 0;
      if (*query)
      {
        const std::string text = item.title + " " + item.group;
        const char* next       = query;
        int previous           = -2;
        for (int j = 0; j < int(text.size()) && *next; ++j)
        {
          if (std::tolower((unsigned char)text[j]) != std::tolower((unsigned char)*next))
          {
            continue;
          }
          score += (j == 0 ? 20 : text[j - 1] == ' ' ? 10 : 0) + (j == previous + 1 ? 6 : 0);
          previous = j;
          ++next;
        }
        if (*next)
        {
          continue;
        }
        score -= previous;
      }
      const auto it = std::find(recent_.begin(), recent_.end(), item.key);
      if (it != recent_.end())
      {
        score += int(recent_.end() - it);
      }
      matches.emplace_back(-score, i);
    }
    std::sort(matches.begin(), matches.end());
    std::vector<int> order;
    order.reserve(matches.size());
    for (auto match : matches)
    {
      order.push_back(match.second);
    }
    return order;
  }

  auto Palette::draw(bool open, std::span<const Command> actions) -> int
  {
    if (open)
    {
      query_[0] = 0;
      cursor_   = 0;
      ImGui::OpenPopup("Quick commands");
    }
    auto* screen = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(screen->GetCenter(), ImGuiCond_Appearing, {.5f, .5f});
    ImGui::SetNextWindowSize(
      {std::min(560.f, screen->WorkSize.x), std::min(400.f, screen->WorkSize.y)});
    if (!ImGui::BeginPopup("Quick commands", ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoResize))
    {
      return -1;
    }
    if (ImGui::IsWindowAppearing())
    {
      ImGui::SetKeyboardFocusHere();
    }
    ImGui::SetNextItemWidth(-1);
    const bool typed = ImGui::InputTextWithHint(
      "##query", "Search commands, settings and entities", query_, sizeof(query_));
    if (typed)
    {
      cursor_ = 0;
    }
    const auto order = results(actions, query_);
    int selected     = -1;
    bool moved       = typed || ImGui::IsWindowAppearing();
    const bool tab   = ImGui::IsKeyPressed(ImGuiKey_Tab);
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow) || (tab && ImGui::GetIO().KeyShift))
    {
      --cursor_;
      moved = true;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow) || (tab && !ImGui::GetIO().KeyShift))
    {
      ++cursor_;
      moved = true;
    }
    cursor_ = std::clamp(cursor_, 0, std::max(0, int(order.size()) - 1));
    if (
      !order.empty() && (ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
                         ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false)))
    {
      selected = order[cursor_];
    }
    ImGui::BeginChild("matches", {0, -ImGui::GetFrameHeight()});
    if (order.empty())
    {
      ImGui::TextDisabled("No matching commands or entities");
    }
    ImGuiListClipper clip;
    clip.Begin(int(order.size()));
    if (moved && !order.empty())
    {
      clip.IncludeItemByIndex(cursor_);
    }
    while (clip.Step())
    {
      for (int i = clip.DisplayStart; i < clip.DisplayEnd; ++i)
      {
        const auto& item = actions[order[i]];
        ImGui::PushID(i);
        if (
          ImGui::Selectable(
            "##command",
            i == cursor_,
            ImGuiSelectableFlags_NoAutoClosePopups,
            {0, ImGui::GetFrameHeight()}))
        {
          selected = order[i];
        }
        if (i == cursor_ && moved)
        {
          ImGui::SetScrollHereY();
        }
        const auto p = ImGui::GetItemRectMin(), q = ImGui::GetItemRectMax();
        auto* d     = ImGui::GetWindowDrawList();
        float right = q.x - ImGui::CalcTextSize(item.group.c_str()).x - 8;
        float y     = p.y + ImGui::GetStyle().FramePadding.y;
        d->AddText({right, y}, color::MUTED, item.group.c_str());
        d->PushClipRect(p, {right - 8, q.y}, true);
        d->AddText({p.x + 8, y}, color::TEXT, item.title.c_str());
        d->PopClipRect();
        ImGui::PopID();
      }
    }
    ImGui::EndChild();
    ImGui::TextDisabled("Up / Down or Tab   Navigate       Enter   Run       Esc   Close");
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false))
    {
      ImGui::CloseCurrentPopup();
      selected = -1;
    } else if (selected >= 0)
    {
      const auto& key = actions[selected].key;
      std::erase(recent_, key);
      recent_.push_front(key);
      if (recent_.size() > 6)
      {
        recent_.pop_back();
      }
      ImGui::CloseCurrentPopup();
    }
    ImGui::EndPopup();
    return selected;
  }

  void item_help(ImStrv heading, ImStrv detail, ImStrv shortcut)
  {
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip) || !ImGui::BeginTooltip())
    {
      return;
    }
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + 22 * ImGui::GetFontSize());
    ImGui::TextUnformatted(heading);
    if (shortcut.length())
    {
      ImGui::SameLine();
      ImGui::TextColored(
        ImGui::ColorConvertU32ToFloat4(color::AXIS[2]), "%.*s", shortcut.length(), shortcut.Begin);
    }
    ImGui::PushStyleColor(ImGuiCol_Text, color::MUTED);
    ImGui::TextUnformatted(detail);
    ImGui::PopStyleColor();
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
  }

  void Activity::notify(std::string title, std::string detail, Kind kind)
  {
    notices_.push_front({std::move(title), std::move(detail), kind, ImGui::GetTime() + 5});
    if (notices_.size() > 32)
    {
      notices_.pop_back();
    }
  }

  void Activity::start(std::string name)
  {
    task_  = std::move(name);
    busy_  = true;
    retry_ = false;
    open   = true;
  }

  void Activity::finish(std::string message, Kind kind, bool retry)
  {
    busy_  = false;
    retry_ = retry;
    open   = retry || kind == Kind::WARNING;
    notify(std::move(message), task_, kind);
  }

  auto Activity::draw(const char* status, float progress, bool cancellable) -> Action
  {
    auto action        = Action::NONE;
    const auto* screen = ImGui::GetMainViewport();
    const ImVec2 corner{
      screen->WorkPos.x + screen->WorkSize.x - 14, screen->WorkPos.y + screen->WorkSize.y - 14};
    const float w = std::min(screen->WorkSize.x, 380.f);
    auto notice   = [](const Notice& item)
    {
      const ImU32 colors[] = {
        color::AXIS[2], color::AXIS[1], IM_COL32(255, 186, 88, 255), color::AXIS[0]};
      ImGui::PushTextWrapPos(0);
      ImGui::PushStyleColor(ImGuiCol_Text, colors[int(item.kind)]);
      ImGui::TextUnformatted(item.title.c_str());
      ImGui::PopStyleColor();
      ImGui::TextDisabled("%s", item.detail.c_str());
      ImGui::PopTextWrapPos();
    };
    if (open)
    {
      ImGui::SetNextWindowPos(corner, ImGuiCond_FirstUseEver, {1, 1});
      ImGui::SetNextWindowSize({w, std::min(310.f, screen->WorkSize.y)}, ImGuiCond_FirstUseEver);
      if (ImGui::Begin("Activity", &open))
      {
        if (busy_)
        {
          ImGui::TextWrapped("%s", task_.c_str());
          ImGui::TextDisabled("%s", status);
          ImGui::ProgressBar(progress, {-1, 0});
          ImGui::BeginDisabled(!cancellable);
          if (ImGui::Button("Cancel"))
          {
            action = Action::CANCEL;
          }
          ImGui::EndDisabled();
        }
        if (retry_ && ImGui::Button("Retry"))
        {
          action = Action::RETRY;
        }
        if (!notices_.empty())
        {
          ImGui::SeparatorText("Recent");
          for (auto& item : notices_)
          {
            notice(item);
            item.expires = 0;
            ImGui::Spacing();
          }
          if (ImGui::Button("Clear history"))
          {
            notices_.clear();
          }
        } else if (!busy_ && !retry_)
        {
          ImGui::TextDisabled("No recent activity");
        }
      }
      ImGui::End();
    } else if (!notices_.empty() && notices_.front().expires > ImGui::GetTime())
    {
      ImGui::SetNextWindowPos(corner, ImGuiCond_Always, {1, 1});
      ImGui::SetNextWindowSize({w, 0});
      ImGui::SetNextWindowSizeConstraints({0, 0}, {w, screen->WorkSize.y * .4f});
      if (
        ImGui::Begin(
          "##notification",
          nullptr,
          ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
            ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoSavedSettings |
            ImGuiWindowFlags_AlwaysAutoResize))
      {
        for (int i = 0; i < std::min(3, int(notices_.size())); ++i)
        {
          if (notices_[i].expires <= ImGui::GetTime())
          {
            break;
          }
          notice(notices_[i]);
        }
        if (ImGui::IsWindowHovered() && ImGui::IsMouseClicked(0))
        {
          open = true;
        }
      }
      ImGui::End();
    }
    return action;
  }

  auto ImageView::uv(ImVec2 p) const -> ImVec2
  {
    return {
      std::clamp(origin.x + p.x / zoom, 0.f, 1.f), std::clamp(origin.y + p.y / zoom, 0.f, 1.f)};
  }

  void ImageView::pan(ImVec2 delta)
  {
    const float limit = 1 - 1 / zoom;
    origin            = {
      std::clamp(origin.x - delta.x / zoom, 0.f, limit),
      std::clamp(origin.y - delta.y / zoom, 0.f, limit)};
  }

  void ImageView::zoom_at(ImVec2 point, float factor)
  {
    const auto before = uv(point);
    zoom              = std::clamp(zoom * factor, 1.f, 128.f);
    origin            = {before.x - point.x / zoom, before.y - point.y / zoom};
    pan({});
  }

  void ImageView::interact(bool compare)
  {
    const auto p = ImGui::GetItemRectMin(), size = ImGui::GetItemRectSize();
    auto& io = ImGui::GetIO();
    const ImVec2 local{(io.MousePos.x - p.x) / size.x, (io.MousePos.y - p.y) / size.y};
    const float half = std::min(8.f, size.x * .02f);
    if (ImGui::IsItemHovered())
    {
      if (io.MouseWheel != 0)
      {
        zoom_at(local, std::pow(1.25f, io.MouseWheel));
      }
      if (ImGui::IsMouseDragging(2))
      {
        pan({io.MouseDelta.x / size.x, io.MouseDelta.y / size.y});
      }
      if (!pinned)
      {
        probe = uv(local);
      }
      if (ImGui::IsMouseClicked(0) && (!compare || std::abs(local.x - split) * size.x > half))
      {
        probe  = uv(local);
        pinned = !pinned;
      }
    }
    auto* d = ImGui::GetWindowDrawList();
    if (compare)
    {
      const float x     = p.x + size.x * split;
      const auto cursor = ImGui::GetCursorScreenPos();
      ImGui::SetCursorScreenPos({x - half, p.y});
      ImGui::InvisibleButton("##split", {2 * half, size.y});
      if (ImGui::IsItemActive())
      {
        split = std::clamp(local.x, .02f, .98f);
      }
      if (ImGui::IsItemActive() || ImGui::IsItemHovered())
      {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
      }
      ImGui::SetCursorScreenPos(cursor);
      d->AddLine({x, p.y}, {x, p.y + size.y}, color::TEXT, 2);
      d->AddCircleFilled({x, p.y + size.y * .5f}, 8, color::BLUE);
      d->AddCircle({x, p.y + size.y * .5f}, 8, color::TEXT);
    }
    if (pinned)
    {
      ImVec2 pt{
        p.x + (probe.x - origin.x) * size.x * zoom, p.y + (probe.y - origin.y) * size.y * zoom};
      d->PushClipRect(p, {p.x + size.x, p.y + size.y}, true);
      d->AddCircle(pt, 6, IM_COL32_BLACK, 16, 3);
      d->AddCircle(pt, 6, color::TEXT, 16, 1);
      d->PopClipRect();
    }
  }
}
