#pragma once

#include "gizmo.h"
#include "widgets.h"

namespace soul::app::widgets
{
  struct ViewportTools
  {
    OverlayStyle style;
    GizmoSettings settings;
    Tool tool = Tool::MOVE;
    Gizmo gizmo;
    bool show_gizmo = true;

    auto draw(ImVec2 origin, ImVec2 size, ImVec2 resolution) -> bool;

    [[nodiscard]]
    auto flying_backward() const -> bool;
  };
}
