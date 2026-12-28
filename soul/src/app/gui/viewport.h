#pragma once

#include "gizmo.h"
#include "widgets.h"

#include <vector>

namespace soul::app::widgets
{
  struct ViewportTools
  {
    OverlayStyle style;
    GizmoSettings settings;
    Tool tool = Tool::MOVE;
    Gizmo gizmo;
    bool show_gizmo = true;

    struct ProjectedIcon
    {
      ImVec2 center;
      float depth;
      int index;
    };

    std::vector<ProjectedIcon> projected_icons;

    auto draw_icons(
      ImVec2 origin,
      ImVec2 size,
      std::span<const float, 16> view_projection,
      std::span<const ViewportIcon> icons,
      bool interactive) -> int;

    auto draw(ImVec2 origin, ImVec2 size, ImVec2 resolution) -> bool;

    [[nodiscard]]
    auto flying_backward() const -> bool;
  };
}
