#include "coordinates.h"

#include "transform_math.h"
#include "widgets.h"

#include <algorithm>
#include <bit>
#include <numbers>

namespace soul::app::widgets
{
  namespace
  {
    using Triple            = std::array<float, 3>;
    constexpr Triple AXES[] = {{1, 0, 0}, {0, 1, 0}, {0, 0, 1}};
    constexpr float DEG     = 180.f / std::numbers::pi_v<float>;
    constexpr float EPS     = 1e-6f;

    auto cross(const Triple& a, const Triple& b) -> Triple
    {
      return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
    }

    auto length(const Triple& a) -> float
    {
      return std::hypot(a[0], a[1], a[2]);
    }

    auto normalized(Triple a) -> Triple
    {
      const float len = length(a);
      if (len > EPS)
      {
        for (auto& v : a)
        {
          v /= len;
        }
      }
      return a;
    }

    void set_direction_component(Triple& direction, int i, float value)
    {
      const int j           = (i + 1) % 3;
      const int k           = (i + 2) % 3;
      const float other     = std::hypot(direction[j], direction[k]);
      const float remaining = std::sqrt(std::max(0.f, 1 - value * value));
      direction[i]          = value;
      direction[j]          = other > EPS ? direction[j] / other * remaining : remaining;
      direction[k]          = other > EPS ? direction[k] / other * remaining : 0;
    }

    auto action(const char* glyph, const char* hint, bool selected = false) -> bool
    {
      ImGui::PushStyleColor(ImGuiCol_Button, selected ? color::BLUE : 0u);
      ImGui::PushStyleColor(ImGuiCol_Text, selected ? color::TEXT : color::MUTED);
      const float size   = ImGui::GetFrameHeight();
      const bool clicked = icon_button(glyph, size);
      ImGui::PopStyleColor(2);
      ImGui::SetItemTooltip("%s", hint);
      return clicked;
    }

    enum class AxisEdit
    {
      NONE,
      NUMBER,
      BUTTON
    };

    auto axis_field(int i, float width, float& value, CoordinateKind kind) -> AxisEdit
    {
      constexpr const char* LABELS[] = {"X", "Y", "Z"};
      const bool direction           = kind == CoordinateKind::DIRECTION;
      const bool degrees             = kind == CoordinateKind::ROTATION_DEGREES;
      ImGui::PushID(i);
      const bool pressed = axis_button(i, width, direction);
      ImGui::PushStyleColor(ImGuiCol_FrameBg, 0u);
      auto& io                      = ImGui::GetIO();
      const bool click_to_type      = io.ConfigDragClickToInputText;
      io.ConfigDragClickToInputText = true;
      const bool edited = ImGui::DragFloat("##value",
                                           &value,
                                           degrees ? .5f : .01f,
                                           direction ? -1.f : 0.f,
                                           direction ? 1.f : 0.f,
                                           degrees ? "%.1f\xc2\xb0" : "%.3f",
                                           direction ? ImGuiSliderFlags_AlwaysClamp : 0);
      io.ConfigDragClickToInputText = click_to_type;
      ImGui::PopStyleColor();
      if (ImGui::IsItemHovered() && !io.WantTextInput)
      {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
      }
      if (kind == CoordinateKind::SCALE && std::abs(value) < EPS && ImGui::IsItemActive())
      {
        ImGui::SetTooltip("Scale must be nonzero");
      } else
      {
        ImGui::SetItemTooltip("Drag to adjust or click to type\n%s = %.7g%s",
                              LABELS[i],
                              value,
                              degrees ? " degrees" : "");
      }
      ImGui::PopID();
      if (pressed)
      {
        value = direction ? (value == 1 ? -1.f : 1.f) : (kind == CoordinateKind::SCALE ? 1.f : 0.f);
        return AxisEdit::BUTTON;
      }
      return edited ? AxisEdit::NUMBER : AxisEdit::NONE;
    }
  }

  auto axis_button(int i, float width, bool direction) -> bool
  {
    constexpr const char* LABELS[] = {"X", "Y", "Z"};
    const auto start               = ImGui::GetCursorScreenPos();
    const float h                  = ImGui::GetFrameHeight();
    const float chip               = std::floor(h * .87f);
    const float radius             = ImGui::GetStyle().FrameRounding;
    auto* draw                     = ImGui::GetWindowDrawList();
    draw->AddRectFilled(
      start, start + ImVec2(width, h), ImGui::GetColorU32(ImGuiCol_FrameBg), radius);
    draw->AddRectFilled(start,
                        start + ImVec2(chip, h),
                        ImGui::GetColorU32(color::AXIS[i], .15f),
                        radius,
                        ImDrawFlags_RoundCornersLeft);
    ImGui::PushStyleColor(ImGuiCol_Button, 0u);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetColorU32(color::AXIS[i], .2f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetColorU32(color::AXIS[i], .32f));
    ImGui::PushStyleColor(ImGuiCol_Text, color::AXIS[i]);
    const bool pressed = ImGui::Button(LABELS[i], {chip, h});
    ImGui::PopStyleColor(4);
    ImGui::SetItemTooltip(direction ? "Point along %s. Click again to reverse." : "Reset %s",
                          LABELS[i]);
    ImGui::SameLine(0, 0);
    ImGui::SetNextItemWidth(std::max(1.f, width - chip));
    return pressed;
  }

  auto coordinates(ImStrv label, std::span<float, 3> xyz, CoordinateKind kind) -> bool
  {
    const bool scale     = kind == CoordinateKind::SCALE;
    const bool direction = kind == CoordinateKind::DIRECTION;
    Triple next          = {xyz[0], xyz[1], xyz[2]};
    ImGui::PushID(label);
    ImGui::BeginGroup();
    const auto link_id      = ImGui::GetID("linked");
    auto* storage           = ImGui::GetStateStorage();
    bool linked             = scale && storage->GetBool(link_id);
    const float h           = ImGui::GetFrameHeight();
    const float gap         = ImGui::GetStyle().ItemSpacing.x;
    const float start       = ImGui::GetCursorPosX();
    const float width       = ImGui::GetContentRegionAvail().x;
    const float label_width = std::max(ImGui::CalcTextSize(label, true).x + (scale ? h : 0),
                                       ImGui::CalcTextSize("Position").x + h);
    const float min_field   = ImGui::GetFontSize() * 4.8f;
    const bool wrap         = width < label_width + h + 3 * min_field + 4 * gap;
    const bool stack        = width < 3 * min_field + 2 * gap;
    const float field_width =
      std::floor((width - 2 * gap - (wrap ? 0.f : label_width + h + 2 * gap)) / 3);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        {3, wrap ? 1.f : ImGui::GetStyle().FramePadding.y});
    ImGui::AlignTextToFramePadding();
    constexpr char SUFFIX[] = "##";
    ImGui::TextUnformatted(
      ImStrv(label.Begin, std::search(label.Begin, label.End, SUFFIX, SUFFIX + 2)));
    if (scale)
    {
      if (ImGui::GetItemRectSize().x + 3 + h <= width)
      {
        ImGui::SameLine(0, 3);
      }
      if (action(linked ? "\xee\x85\x97###link" : "\xee\x85\xaf###link",
                 linked ? "Unlink scale" : "Link scale to preserve proportions",
                 linked))
      {
        linked = !linked;
        storage->SetBool(link_id, linked);
      }
    }
    if (ImGui::GetItemRectMax().x + h <= ImGui::GetCursorScreenPos().x + width)
    {
      ImGui::SameLine();
      ImGui::SetCursorPosX(start + width - h);
    }
    if (direction)
    {
      if (action("\xee\xa3\x94", "Reverse direction"))
      {
        for (auto& v : next)
        {
          v = -v;
        }
      }
    } else if (action("\xee\x97\x95", "Reset all three axes"))
    {
      next.fill(scale ? 1.f : 0.f);
    }
    ImGui::PopStyleVar();
    if (!wrap)
    {
      ImGui::SameLine();
      ImGui::SetCursorPosX(start + label_width + gap);
    }
    for (int i = 0; i < 3; ++i)
    {
      if (i && !stack)
      {
        ImGui::SameLine();
      }
      float v         = next[i];
      const auto edit = axis_field(i, stack ? width : field_width, v, kind);
      if (edit == AxisEdit::NONE || !std::isfinite(v) || v == next[i])
      {
        continue;
      }
      if (direction)
      {
        set_direction_component(next, i, v);
      } else if (linked && edit == AxisEdit::NUMBER && std::abs(next[i]) > EPS)
      {
        const float ratio = v / next[i];
        for (auto& n : next)
        {
          n *= ratio;
        }
        next[i] = v;
      } else
      {
        next[i] = v;
      }
    }
    ImGui::EndGroup();
    ImGui::PopID();
    for (float v : next)
    {
      if (!std::isfinite(v) || (scale && std::abs(v) < EPS))
      {
        return false;
      }
    }
    if (std::equal(next.begin(), next.end(), xyz.begin()))
    {
      return false;
    }
    std::copy(next.begin(), next.end(), xyz.begin());
    return true;
  }

  namespace
  {
    auto column(std::span<float, 16> matrix, int i) -> Triple
    {
      return {matrix[i], matrix[i + 4], matrix[i + 8]};
    }

    auto dot(const Triple& a, const Triple& b) -> float
    {
      return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
    }

    using Basis = std::array<Triple, 3>;

    auto basis(const Triple& degrees) -> Basis
    {
      const float cx = std::cos(degrees[0] / DEG), sx = std::sin(degrees[0] / DEG);
      const float cy = std::cos(degrees[1] / DEG), sy = std::sin(degrees[1] / DEG);
      const float cz = std::cos(degrees[2] / DEG), sz = std::sin(degrees[2] / DEG);
      const Triple x = {cz * cy, sz * cy, -sy};
      const Triple y = {cz * sy * sx - sz * cx, sz * sy * sx + cz * cx, cy * sx};
      return {x, y, cross(x, y)};
    }

    auto rotation_input(std::span<float, 16> matrix, const Basis& frame) -> bool
    {
      const auto& [x, y, z]  = frame;
      const float horizontal = std::hypot(x[0], x[1]);
      Triple angles = {DEG * (horizontal > EPS ? std::atan2(y[2], z[2]) : std::atan2(-z[1], y[1])),
                       DEG * std::atan2(-x[2], horizontal),
                       horizontal > EPS ? DEG * std::atan2(x[1], x[0]) : 0.f};

      auto* storage         = ImGui::GetStateStorage();
      const ImGuiID ids[]   = {ImGui::GetID("rx"), ImGui::GetID("ry"), ImGui::GetID("rz")};
      const Triple previous = {
        storage->GetFloat(ids[0]), storage->GetFloat(ids[1]), storage->GetFloat(ids[2])};
      const auto cached = basis(previous);
      bool matches      = true;
      for (int i = 0; i < 3; ++i)
      {
        for (int j = 0; j < 3; ++j)
        {
          matches &= std::abs(frame[i][j] - cached[i][j]) < 1e-5f;
        }
      }
      if (matches)
      {
        angles = previous;
      }
      if (!coordinates("Rotation", angles, CoordinateKind::ROTATION_DEGREES))
      {
        return false;
      }

      const auto next = basis(angles);
      for (int i = 0; i < 3; ++i)
      {
        storage->SetFloat(ids[i], angles[i]);
        const auto col     = column(matrix, i);
        const Triple local = {dot(x, col), dot(y, col), dot(z, col)};
        for (int j = 0; j < 3; ++j)
        {
          matrix[j * 4 + i] = local[0] * next[0][j] + local[1] * next[1][j] + local[2] * next[2][j];
        }
      }
      return true;
    }
  }

  auto transform_input(ImStrv id, std::span<float, 16> matrix) -> bool
  {
    ImGui::PushID(id);
    Triple position = column(matrix, 3);
    bool changed    = coordinates("Position", position);
    if (changed)
    {
      for (int i = 0; i < 3; ++i)
      {
        matrix[i * 4 + 3] = position[i];
      }
    }

    Basis frame         = {column(matrix, 0), column(matrix, 1), column(matrix, 2)};
    Triple scale        = {length(frame[0]), length(frame[1]), length(frame[2])};
    const auto sign_id  = ImGui::GetID("scale signs");
    auto* storage       = ImGui::GetStateStorage();
    int signs           = storage->GetInt(sign_id);
    const bool mirrored = dot(cross(frame[0], frame[1]), frame[2]) < 0;
    if (mirrored != (std::popcount(unsigned(signs)) % 2 != 0))
    {
      signs ^= 1;
    }
    for (int i = 0; i < 3; ++i)
    {
      if (signs & (1 << i))
      {
        scale[i] = -scale[i];
      }
      if (std::abs(scale[i]) > EPS)
      {
        for (float& v : frame[i])
        {
          v /= scale[i];
        }
      }
    }
    frame[2] = normalized(cross(frame[0], frame[1]));
    frame[1] = cross(frame[2], frame[0]);
    ImGui::BeginDisabled(length(frame[2]) < EPS || std::abs(scale[2]) < EPS);
    changed |= rotation_input(matrix, frame);
    ImGui::EndDisabled();
    const Triple before = scale;
    if (coordinates("Scale", scale, CoordinateKind::SCALE))
    {
      signs = 0;
      for (int i = 0; i < 3; ++i)
      {
        if (scale[i] < 0)
        {
          signs |= 1 << i;
        }
        if (scale[i] == before[i])
        {
          continue;
        }
        for (int j = 0; j < 3; ++j)
        {
          float& value = matrix[j * 4 + i];
          value =
            std::abs(before[i]) > EPS ? (value / before[i]) * scale[i] : AXES[i][j] * scale[i];
        }
      }
      storage->SetInt(sign_id, signs);
      changed = true;
    }
    ImGui::PopID();
    return changed;
  }

  auto direction_sphere(ImStrv id, std::span<float, 3> direction) -> bool
  {
    ImGui::PushID(id);
    ImGui::BeginGroup();
    const float em      = ImGui::GetFontSize();
    const float width   = std::max(1.f, ImGui::GetContentRegionAvail().x);
    const float side    = std::min(width, 7.f * em);
    const float radius  = std::max(1.f, side * .5f - 7);
    const auto p        = ImGui::GetCursorScreenPos();
    const auto center   = p + ImVec2(side, side) * .5f;
    auto* draw          = ImGui::GetWindowDrawList();
    const Triple before = {direction[0], direction[1], direction[2]};
    auto* storage       = ImGui::GetStateStorage();
    const auto sign     = ImGui::GetID("back");
    int back            = std::abs(before[2]) > EPS ? int(before[2] < 0) : storage->GetInt(sign);
    ImGui::InvisibleButton("##globe", {side, side});
    const bool active = ImGui::IsItemActive();
    if (active)
    {
      const auto offset = ImGui::GetMousePos() - center;
      const float scale = std::max(radius, std::hypot(offset.x, offset.y));
      direction[0]      = offset.x / scale;
      direction[1]      = -offset.y / scale;
      direction[2] =
        (back ? -1.f : 1.f) *
        std::sqrt(std::max(0.f, 1 - direction[0] * direction[0] - direction[1] * direction[1]));
    }
    ImGui::SetItemTooltip("Drag to aim / Choose +Z or -Z for depth");
    const float gap            = ImGui::GetStyle().ItemSpacing.x;
    const bool inline_controls = width >= side + gap + 8 * em;
    if (inline_controls)
    {
      ImGui::SameLine();
    }
    ImGui::BeginGroup();
    if (inline_controls)
    {
      ImGui::Dummy({1, em * .5f});
    }
    const char* modes[] = {"+Z", "-Z"};
    if (segments(
          "depth", modes, back, std::min(8 * em, inline_controls ? width - side - gap : width)))
    {
      direction[2] = -direction[2];
    }
    storage->SetInt(sign, back);
    const float planar = std::hypot(direction[0], direction[2]);
    ImGui::TextDisabled("Yaw    %6.1f\xc2\xb0",
                        planar < EPS ? 0.f : DEG * std::atan2(direction[0], direction[2]));
    ImGui::TextDisabled("Pitch  %6.1f\xc2\xb0", DEG * std::atan2(direction[1], planar));
    ImGui::EndGroup();

    draw->AddCircleFilled(center, radius, ImGui::GetColorU32(color::SURFACE), 48);
    for (int i = 1; i <= 16; ++i)
    {
      const float t = float(i) / 17;
      draw->AddCircleFilled(center - ImVec2(.32f, .45f) * (radius * t),
                            radius * (1 - t),
                            IM_COL32(150, 184, 236, 10),
                            48);
    }
    draw->AddCircle(center, radius, ImGui::GetColorU32(active ? color::BLUE : color::MUTED), 48);
    const auto guide = IM_COL32(181, 201, 237, 70);
    draw->AddEllipse(center, {radius * .54f, radius}, guide);
    draw->AddEllipse(center, {radius, radius * .54f}, guide);
    draw->AddLine(center - ImVec2(radius, 0),
                  center + ImVec2(radius, 0),
                  ImGui::GetColorU32(color::AXIS[0], .65f));
    draw->AddLine(center - ImVec2(0, radius),
                  center + ImVec2(0, radius),
                  ImGui::GetColorU32(color::AXIS[1], .65f));
    const ImVec2 tip = center + ImVec2(direction[0], -direction[1]) * radius;
    const auto gold  = IM_COL32(255, 202, 108, 255);
    draw->AddLine(center, tip, gold, 2);
    draw->AddCircleFilled(tip, 7, color::PANEL);
    draw->AddCircleFilled(tip, 5, gold);
    if (back)
    {
      draw->AddCircleFilled(tip, 2.5f, color::PANEL);
    }
    ImGui::EndGroup();
    ImGui::PopID();
    return !std::equal(before.begin(), before.end(), direction.begin());
  }

  auto light_direction_input(ImStrv label, std::span<float, 16> world) -> bool
  {
    const auto from = normalized(column(world, 2));
    if (length(from) < EPS)
    {
      return false;
    }
    auto to      = from;
    bool changed = coordinates(label, to, CoordinateKind::DIRECTION);
    changed |= direction_sphere(label, to);
    if (!changed)
    {
      return false;
    }
    auto axis          = cross(from, to);
    const float sine   = length(axis);
    const float cosine = dot(from, to);
    if (sine < EPS)
    {
      if (cosine > 0)
      {
        return false;
      }
      axis = cross(from, AXES[std::abs(from[0]) < .9f ? 0 : 1]);
    }
    impl::rotate_basis(world, normalized(axis), std::atan2(sine, cosine));
    return true;
  }
}
