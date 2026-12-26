#pragma once

#include <span>

#include <imgui/imgui.h>

namespace renderlab::gui
{
  enum class CoordinateKind
  {
    POSITION,
    ROTATION_DEGREES,
    SCALE,
    DIRECTION
  };

  auto coordinates(
    ImStrv label, std::span<float, 3> xyz, CoordinateKind kind = CoordinateKind::POSITION) -> bool;

  auto direction_sphere(ImStrv id, std::span<float, 3> direction) -> bool;

  auto transform_input(ImStrv id, std::span<float, 16> matrix) -> bool;
  auto light_direction_input(ImStrv label, std::span<float, 16> world) -> bool;
}
