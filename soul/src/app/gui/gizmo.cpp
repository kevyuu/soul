#include "gizmo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>

#include <imgui/imgui_internal.h>

#include "transform_math.h"
#include "widgets.h"

namespace soul::app::widgets
{
  namespace
  {
    constexpr ImU32 SHADOW    = IM_COL32(5, 10, 18, 155);
    constexpr ImU32 HIGHLIGHT = IM_COL32(255, 211, 105, 255);
    constexpr float PI        = std::numbers::pi_v<float>;
    constexpr int STEPS       = 80;
    using Matrix              = std::span<const float, 16>;
    using Direction           = std::array<float, 3>;

    auto length(ImVec2 v) -> float
    {
      return std::hypot(v.x, v.y);
    }

    auto normalized(ImVec2 v) -> ImVec2
    {
      return v / std::max(.00001f, length(v));
    }

    auto cross(ImVec2 u, ImVec2 v) -> float
    {
      return u.x * v.y - u.y * v.x;
    }

    auto distance(ImVec2 p, ImVec2 a, ImVec2 b) -> float
    {
      const auto edge = b - a;
      const auto t    = ImDot(p - a, edge) / std::max(.00001f, ImDot(edge, edge));
      return length(p - (a + edge * std::clamp(t, 0.f, 1.f)));
    }

    auto snap(float value, float step) -> float
    {
      return step > 0 ? std::round(value / step) * step : value;
    }

    void readout(ImVec2 center, float radius, const char* text)
    {
      auto* draw     = ImGui::GetWindowDrawList();
      const auto min = draw->GetClipRectMin();
      const auto max = draw->GetClipRectMax();
      const ImVec2 pad(10, 5);
      const ImVec2 box = ImGui::CalcTextSize(text) + pad * 2;
      if (max.x - min.x < box.x || max.y - min.y < box.y)
      {
        return;
      }
      const float offset = radius + 42;
      const float y =
        center.y + offset + box.y < max.y ? center.y + offset : center.y - offset - box.y;
      const ImVec2 pos(std::clamp(center.x - box.x * .5f, min.x, max.x - box.x),
                       std::clamp(y, min.y, max.y - box.y));
      draw->AddRectFilled(pos, pos + box, IM_COL32(14, 17, 23, 230), 6);
      draw->AddRect(pos, pos + box, IM_COL32(255, 255, 255, 48), 6);
      draw->AddText(pos + pad, color::TEXT, text);
    }

    struct Axis
    {
      Direction world{};
      ImVec2 pixels;
      float perspective = 0;
    };

    struct Projection
    {
      ImVec2 center;
      Axis axes[3];
      float scale = 0;

      Projection(Matrix vp, Matrix model, ImVec2 min, ImVec2 size, bool local)
      {
        const auto project = [&](int row)
        {
          return vp[row] * model[3] + vp[row + 1] * model[7] + vp[row + 2] * model[11] +
                 vp[row + 3];
        };
        const float w = project(12);
        if (size.x <= 0 || size.y <= 0 || w <= .00001f || project(8) < 0 || project(8) > w)
        {
          return;
        }
        const ImVec2 ndc = {project(0) / w, project(4) / w};
        center           = min + (ndc + ImVec2(1, 1)) * size * .5f;

        ImVec2 basis[3];
        float xx = 0, yy = 0, xy = 0;
        for (int i = 0; i < 3; ++i)
        {
          basis[i] = (ImVec2(vp[i], vp[i + 4]) - ndc * vp[i + 12]) * size * (.5f / w);
          xx += basis[i].x * basis[i].x;
          yy += basis[i].y * basis[i].y;
          xy += basis[i].x * basis[i].y;
        }
        scale = std::sqrt(.5f * (xx + yy + std::hypot(xx - yy, 2 * xy)));
        for (int i = 0; i < 3; ++i)
        {
          auto& axis    = axes[i];
          axis.world[i] = 1.f;
          if (local)
          {
            const float extent = std::hypot(model[i], model[i + 4], model[i + 8]);
            if (extent > .00001f)
            {
              axis.world = {model[i] / extent, model[i + 4] / extent, model[i + 8] / extent};
            }
          }
          for (int row = 0; row < 3; ++row)
          {
            axis.pixels += basis[row] * axis.world[row];
            axis.perspective += vp[row + 12] * axis.world[row] / w;
          }
        }
      }
    };

    auto plane_delta(ImVec2 delta, const Axis& u, const Axis& v) -> ImVec2
    {
      const float det = cross(u.pixels, v.pixels);
      const ImVec2 q(cross(delta, v.pixels) / det, cross(u.pixels, delta) / det);
      const float denominator = 1 - q.x * u.perspective - q.y * v.perspective;
      return denominator > .00001f ? q / denominator : ImVec2();
    }

    struct Plane
    {
      ImVec2 points[4];
      bool visible = false;

      auto setup(ImVec2 center, ImVec2 u, ImVec2 v, ImVec2 mouse, float radius) -> bool
      {
        if (std::abs(cross(u, v)) < .35f)
        {
          return false;
        }
        if (cross(u, v) < 0)
        {
          std::swap(u, v);
        }
        visible          = true;
        const float edge = radius * .24f;
        const auto p     = center + (u + v) * edge;
        u *= edge;
        v *= edge;
        points[0]       = p;
        points[1]       = p + u;
        points[2]       = p + u + v;
        points[3]       = p + v;
        const float det = cross(u, v);
        const float x   = cross(mouse - p, v) / det;
        const float y   = cross(u, mouse - p) / det;
        return x >= -.1f && x <= 1.1f && y >= -.1f && y <= 1.1f;
      }

      void paint(ImDrawList* draw, ImU32 ink, bool hot) const
      {
        if (visible)
        {
          draw->AddConvexPolyFilled(points, 4, ImGui::GetColorU32(ink, hot ? .65f : .30f));
          draw->AddPolyline(points, 4, SHADOW, ImDrawFlags_Closed, 3);
          draw->AddPolyline(points, 4, ink, ImDrawFlags_Closed, 1.5f);
        }
      }
    };

    void paint_axis(ImDrawList* draw,
                    ImVec2 center,
                    ImVec2 axis,
                    float radius,
                    int index,
                    Tool tool,
                    ImU32 ink,
                    bool hot)
    {
      const ImVec2 side(-axis.y, axis.x);
      const auto tip    = center + axis * radius;
      const auto end    = tip - axis * (tool == Tool::MOVE ? 10.f : 3.f);
      const float width = hot ? 4.f : 2.5f;
      draw->AddLine(center, end, SHADOW, width + 2.5f);
      draw->AddLine(center, end, ink, width);
      if (tool == Tool::MOVE)
      {
        draw->AddTriangleFilled(
          tip + axis * 4, end + side * 8 - axis, end - side * 8 - axis, SHADOW);
        draw->AddTriangleFilled(tip + axis * 2, end + side * 6, end - side * 6, ink);
      } else
      {
        draw->AddRectFilled(tip - ImVec2(7, 7), tip + ImVec2(7, 7), SHADOW, 3);
        draw->AddRectFilled(tip - ImVec2(6, 6), tip + ImVec2(6, 6), ink, 2);
      }
      const auto label    = tip + axis * 20;
      const char* names[] = {"X", "Y", "Z"};
      draw->AddCircleFilled(label, ImGui::GetFontSize() * .64f, IM_COL32(10, 13, 20, 215));
      draw->AddText(label - ImGui::CalcTextSize(names[index]) * .5f, ink, names[index]);
    }

  }

  struct Gizmo::Geometry
  {
    ImVec2 axes[3];
    ImVec2 rings[3][STEPS + 1];
    Plane planes[3];
    Handle hit = Handle::NONE;
    int index  = 0;
    ImVec2 tangent;

    Geometry(const Projection& frame, ImVec2 center, ImVec2 mouse, float radius, Tool tool)
    {
      float nearest = 8;
      for (int i = 0; i < 3; ++i)
      {
        const auto projected = frame.axes[i].pixels;
        if (length(projected) > frame.scale * .06f)
        {
          axes[i] = normalized(projected);
        }
      }
      for (int i = 0; i < 3; ++i)
      {
        const int j = (i + 1) % 3;
        const int k = (i + 2) % 3;
        if (tool == Tool::ROTATE)
        {
          const auto u = frame.axes[j].pixels * (radius / frame.scale);
          const auto v = frame.axes[k].pixels * (radius / frame.scale);
          for (int n = 0; n <= STEPS; ++n)
          {
            const float angle = 2 * PI * n / STEPS;
            rings[i][n]       = center + u * std::cos(angle) + v * std::sin(angle);
            if (n > 0)
            {
              const auto d = distance(mouse, rings[i][n - 1], rings[i][n]);
              if (d < nearest)
              {
                nearest = d;
                hit     = Handle::AXIS;
                index   = i;
                tangent = normalized(rings[i][n] - rings[i][n - 1]);
              }
            }
          }
        } else
        {
          if (tool == Tool::MOVE && planes[i].setup(center, axes[j], axes[k], mouse, radius))
          {
            hit     = Handle::PLANE;
            index   = i;
            nearest = 0;
          }
          if (length(axes[i]) > 0)
          {
            const float d =
              distance(mouse, center + axes[i] * 13, center + axes[i] * (radius + 21));
            if (d < nearest)
            {
              nearest = d;
              hit     = Handle::AXIS;
              index   = i;
              tangent = axes[i];
            }
          }
        }
      }
      if (tool == Tool::SCALE && length(mouse - center) <= 12)
      {
        hit = Handle::UNIFORM;
      }
    }

    void paint(ImVec2 center, float radius, Tool tool, Handle hot, int focused, bool dragging) const
    {
      auto* draw = ImGui::GetWindowDrawList();
      if (hot != Handle::NONE)
      {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
      }
      if (tool == Tool::ROTATE)
      {
        draw->AddCircle(center, radius + 7, IM_COL32(255, 255, 255, 155), 96, 1.5f);
      }
      for (int i = 0; i < 3; ++i)
      {
        const bool selected = hot == Handle::AXIS && focused == i;
        const ImU32 ink     = selected ? HIGHLIGHT : color::AXIS[i];
        if (tool == Tool::ROTATE)
        {
          const float width = selected ? 4.f : 2.5f;
          draw->AddPolyline(rings[i], STEPS, SHADOW, ImDrawFlags_Closed, width + 2);
          draw->AddPolyline(rings[i], STEPS, ink, ImDrawFlags_Closed, width);
        } else
        {
          const bool plane = hot == Handle::PLANE && focused == i;
          planes[i].paint(draw, plane ? HIGHLIGHT : color::AXIS[i], plane);
          if (length(axes[i]) > 0)
          {
            paint_axis(draw, center, axes[i], radius, i, tool, ink, selected);
          }
        }
      }
      if (tool == Tool::SCALE)
      {
        const ImVec2 grip(9, 9);
        draw->AddRectFilled(center - grip, center + grip, color::PANEL, 4);
        draw->AddRect(
          center - grip, center + grip, hot == Handle::UNIFORM ? HIGHLIGHT : color::TEXT, 4, 0, 2);
        draw->AddRectFilled(center - ImVec2(3, 3), center + ImVec2(3, 3), color::TEXT, 1);
        if (hot == Handle::UNIFORM && !dragging)
        {
          readout(center, radius, "Uniform scale");
        }
      } else
      {
        draw->AddCircleFilled(center, 6, color::PANEL);
        draw->AddCircle(center, 5, color::TEXT, 24, 2);
      }
      if (!dragging && hot == Handle::PLANE)
      {
        const char* labels[] = {"YZ plane", "XZ plane", "XY plane"};
        readout(center, radius, labels[focused]);
      }
    }
  };

  auto Gizmo::draw(ImStrv id,
                   ImVec2 min,
                   ImVec2 size,
                   Matrix vp,
                   std::span<float, 16> world,
                   Tool tool,
                   const GizmoSettings& settings) -> bool
  {
    const auto widget = ImGui::GetID(id);
    if (ImGui::GetActiveID() != widget)
    {
      handle_ = Handle::NONE;
    }
    if (active())
    {
      tool = tool_;
    }
    const bool local = settings.local || tool == Tool::SCALE;
    const Projection frame(vp, active() ? Matrix(original_) : Matrix(world), min, size, local);
    if (frame.scale < .00001f)
    {
      handle_ = Handle::NONE;
      return false;
    }
    auto center = frame.center;
    if (active() && tool == Tool::MOVE)
    {
      const Projection current(vp, world, min, size, local);
      if (current.scale > 0)
      {
        center = current.center;
      }
    }
    const auto mouse   = ImGui::GetMousePos();
    const float radius = std::clamp(
      .21f * std::min(size.x, size.y), ImGui::GetFontSize() * 3, ImGui::GetFontSize() * 4.8f);
    const Geometry geometry(frame, center, mouse, radius, tool);

    ImGui::PushClipRect(min, min + size, true);
    bool hovered = false;
    bool held    = false;
    if (geometry.hit != Handle::NONE || active())
    {
      const ImVec2 half_size(radius + 30, radius + 30);
      const ImRect bounds(center - half_size, center + half_size);
      if (ImGui::ItemAdd(bounds, widget, nullptr, ImGuiItemFlags_NoNav))
      {
        ImGui::ButtonBehavior(bounds, widget, &hovered, &held, ImGuiButtonFlags_NoNavFocus);
      }
    }
    if (held && !active() && geometry.hit != Handle::NONE)
    {
      handle_      = geometry.hit;
      axis_        = geometry.index;
      tool_        = tool;
      direction_   = geometry.tangent;
      start_mouse_ = mouse;
      std::ranges::copy(world, original_.begin());
    }
    const bool released = active() && ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    if (!held && !released)
    {
      handle_ = Handle::NONE;
    }

    const auto hot = active() ? handle_ : (hovered ? geometry.hit : Handle::NONE);
    geometry.paint(center, radius, tool, hot, active() ? axis_ : geometry.index, active());
    if (!active())
    {
      ImGui::PopClipRect();
      return false;
    }

    char text[96]       = {};
    auto next           = original_;
    const ImVec2 delta  = mouse - start_mouse_;
    const float drag    = ImDot(delta, direction_);
    const bool snapping = settings.snapping != ImGui::GetIO().KeyCtrl;
    const auto& axis    = frame.axes[axis_];
    const auto& u       = frame.axes[(axis_ + 1) % 3];
    const auto& v       = frame.axes[(axis_ + 2) % 3];
    if (ImGui::IsKeyPressed(ImGuiKey_Escape))
    {
      ImGui::ClearActiveID();
      handle_ = Handle::NONE;
    } else if (tool == Tool::MOVE)
    {
      const float step = snapping ? settings.move_step : 0;
      if (handle_ == Handle::PLANE)
      {
        auto amount = plane_delta(delta, u, v);
        amount.x    = snap(amount.x, step);
        amount.y    = snap(amount.y, step);
        for (int i = 0; i < 3; ++i)
        {
          next[4 * i + 3] += u.world[i] * amount.x + v.world[i] * amount.y;
        }
        std::snprintf(text,
                      sizeof(text),
                      "%c  %+.3f    %c  %+.3f",
                      'X' + (axis_ + 1) % 3,
                      amount.x,
                      'X' + (axis_ + 2) % 3,
                      amount.y);
      } else
      {
        const float denominator = length(axis.pixels) - drag * axis.perspective;
        if (denominator > .00001f)
        {
          const float amount = snap(drag / denominator, step);
          for (int i = 0; i < 3; ++i)
          {
            next[4 * i + 3] += axis.world[i] * amount;
          }
          std::snprintf(text, sizeof(text), "%c   %+.3f", 'X' + axis_, amount);
        } else
        {
          std::ranges::copy(world, next.begin());
        }
      }
    } else if (tool == Tool::SCALE)
    {
      const bool uniform  = handle_ == Handle::UNIFORM;
      const float change  = (uniform ? delta.x - delta.y : drag) / radius;
      const float factor  = std::max(.01f, 1 + snap(change, snapping ? settings.scale_step : 0));
      const char* names[] = {"X", "Y", "Z"};
      std::snprintf(text, sizeof(text), "%s   %.2f x", uniform ? "XYZ" : names[axis_], factor);
      for (int row = 0; row < 3; ++row)
      {
        for (int col = 0; col < 3; ++col)
        {
          if (uniform || col == axis_)
          {
            next[row * 4 + col] *= factor;
          }
        }
      }
    } else
    {
      const auto parameter = [&](ImVec2 p)
      {
        return std::atan2(cross(u.pixels, p), cross(p, v.pixels));
      };
      float angle = drag / radius;
      if (std::abs(cross(u.pixels, v.pixels)) > .08f * frame.scale * frame.scale)
      {
        angle =
          std::remainder(parameter(mouse - center) - parameter(start_mouse_ - center), 2 * PI);
      }
      angle = snap(angle, snapping ? settings.rotation_degrees * PI / 180 : 0);
      std::snprintf(text, sizeof(text), "%c   %+.1f deg", 'X' + axis_, angle * 180 / PI);
      impl::rotate_basis(next, axis.world, angle);
    }
    if (released)
    {
      handle_ = Handle::NONE;
    } else if (text[0])
    {
      readout(center, radius, text);
    }
    ImGui::PopClipRect();
    if (std::ranges::equal(world, next))
    {
      return false;
    }
    std::ranges::copy(next, world.begin());
    return true;
  }
}
