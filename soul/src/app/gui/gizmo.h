#pragma once

#include <array>
#include <span>

#include <imgui/imgui.h>

namespace soul::app::widgets
{
  enum class Tool
  {
    MOVE,
    ROTATE,
    SCALE
  };

  struct GizmoSettings
  {
    bool local             = false;
    bool snapping          = false;
    float move_step        = .25f;
    float rotation_degrees = 15.f;
    float scale_step       = .1f;
  };

  class Gizmo
  {
    enum class Handle
    {
      NONE,
      AXIS,
      PLANE,
      UNIFORM
    };

    struct Geometry;

    Handle handle_ = Handle::NONE;
    int axis_      = 0;
    Tool tool_     = Tool::MOVE;
    ImVec2 start_mouse_;
    ImVec2 direction_;
    std::array<float, 16> original_{};

  public:
    [[nodiscard]]
    auto active() const -> bool
    {
      return handle_ != Handle::NONE;
    }

    auto draw(ImStrv id,
              ImVec2 min,
              ImVec2 size,
              std::span<const float, 16> view_projection,
              std::span<float, 16> world,
              Tool tool,
              const GizmoSettings& settings = {}) -> bool;
  };
}
