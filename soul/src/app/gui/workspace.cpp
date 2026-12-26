#include "widgets.h"

#include <algorithm>

#include <imgui/imgui_internal.h>

namespace soul::app::widgets
{
  namespace
  {
    void draw_dock_menus()
    {
      const auto& context = *ImGui::GetCurrentContext();
      const auto& style   = context.Style;
      if (style.WindowMenuButtonPosition == ImGuiDir_None)
      {
        return;
      }
      for (const auto& entry : context.DockContext.Nodes.Data)
      {
        const auto* node = static_cast<const ImGuiDockNode*>(entry.val_p);
        if (!node || !node->HostWindow || !node->HasWindowMenuButton || !node->TabBar ||
            node->TabBar->CurrFrameVisible != context.FrameCount || node->IsHiddenTabBar() ||
            node->IsNoTabBar())
        {
          continue;
        }

        const float size = node->TabBar->BarRect.GetHeight() - 2 * style.FramePadding.y;
        if (size <= 0)
        {
          continue;
        }
        const float pad   = style.WindowBorderSize + style.FramePadding.x;
        const float close = node->HasCloseButton ? size + style.ItemInnerSpacing.x : 0;
        const float x     = style.WindowMenuButtonPosition == ImGuiDir_Right
                              ? node->Size.x - pad - close - size
                              : pad;
        const auto pos    = node->Pos + ImVec2(x, style.FramePadding.y);
        const auto id     = ImHashStr(ImStrv("#COLLAPSE"), node->ID);
        const bool hot    = context.HoveredId == id || context.NavId == id;
        const bool held   = context.ActiveId == id;
        auto* draw        = node->HostWindow->DrawList;
        const auto bg     = node->IsFocused ? ImGuiCol_TitleBgActive : ImGuiCol_TitleBg;
        draw->AddRectFilled(pos, pos + ImVec2(size, size), ImGui::GetColorU32(bg));
        if (hot || held)
        {
          draw->AddRectFilled(
            pos,
            pos + ImVec2(size, size),
            ImGui::GetColorU32(held ? ImGuiCol_ButtonActive : ImGuiCol_ButtonHovered),
            size * .23f);
        }
        for (float offset : {.21f, .5f, .79f})
        {
          draw->AddCircleFilled(pos + ImVec2(size * offset, size * .5f),
                                size * .092f,
                                ImGui::GetColorU32(hot || held ? color::TEXT : color::MUTED));
        }
      }
    }
  }

  void dock_workspace(ImGuiID id, const Workspace& windows, bool reset)
  {
    if (!(ImGui::GetIO().ConfigFlags & ImGuiConfigFlags_DockingEnable))
    {
      return;
    }
    const auto* viewport = ImGui::GetMainViewport();
    if (reset || !ImGui::DockBuilderGetNode(id))
    {
      ImGui::DockBuilderRemoveNode(id);
      ImGui::DockBuilderAddNode(id, ImGuiDockNodeFlags_DockSpace);
      ImGui::DockBuilderSetNodeSize(id, viewport->WorkSize);
      ImGuiID canvas = id;
      ImGuiID upper  = id;
      ImGuiID lower  = id;
      if (!windows.hierarchy.empty() || !windows.inspectors.empty())
      {
        const float ratio =
          std::clamp(21 * ImGui::GetFontSize() / std::max(1.f, viewport->WorkSize.x), .18f, .42f);
        ImGui::DockBuilderSplitNode(id, ImGuiDir_Right, ratio, &upper, &canvas);
        lower = upper;
        if (!windows.hierarchy.empty() && !windows.inspectors.empty())
        {
          ImGui::DockBuilderSplitNode(upper, ImGuiDir_Up, .32f, &upper, &lower);
        }
      }
      for (auto name : windows.viewports)
      {
        ImGui::DockBuilderDockWindow(name, canvas);
      }
      for (auto name : windows.hierarchy)
      {
        ImGui::DockBuilderDockWindow(name, upper);
      }
      for (auto name : windows.inspectors)
      {
        ImGui::DockBuilderDockWindow(name, lower);
      }
      ImGui::DockBuilderFinish(id);
    }
    ImGui::DockSpaceOverViewport(id, viewport);
    draw_dock_menus();
  }
}
