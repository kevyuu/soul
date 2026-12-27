#pragma once

#include "types.h"

#include <span>

#include <imgui/imgui.h>

namespace soul::app::widgets
{
  auto axis_button(int i, float width, bool direction) -> bool;

  auto coordinates(ImStrv label,
                   std::span<float, 3> xyz,
                   CoordinateKind kind = CoordinateKind::POSITION) -> bool;

  auto direction_sphere(ImStrv id, std::span<float, 3> direction) -> bool;

  auto transform_input(ImStrv id, std::span<float, 16> matrix) -> bool;
  auto light_direction_input(ImStrv label, std::span<float, 16> world) -> bool;
}
