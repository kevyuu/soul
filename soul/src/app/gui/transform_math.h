#pragma once

#include <array>
#include <cmath>
#include <span>

namespace soul::app::widgets::impl
{
  inline void rotate_basis(std::span<float, 16> model,
                           const std::array<float, 3>& axis,
                           float angle)
  {
    const float c = std::cos(angle);
    const float s = std::sin(angle);
    for (int col = 0; col < 3; ++col)
    {
      const std::array<float, 3> v = {model[col], model[col + 4], model[col + 8]};
      const float dot              = v[0] * axis[0] + v[1] * axis[1] + v[2] * axis[2];
      for (int i = 0; i < 3; ++i)
      {
        const int j = (i + 1) % 3;
        const int k = (i + 2) % 3;
        model[i * 4 + col] =
          v[i] * c + (axis[j] * v[k] - axis[k] * v[j]) * s + axis[i] * dot * (1 - c);
      }
    }
  }
}
