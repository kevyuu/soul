#include "coordinates.h"
#include "scene_tree.h"
#include "viewport.h"

#include <algorithm>
#include <array>
#include <cmath>

#include <DirectXMath.h>

using namespace DirectX;
using namespace soul::app::widgets;

namespace
{
  struct Studio
  {
    ViewportTools tools;
    std::array<float, 16> world    = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    std::array<float, 3> direction = {-.384f, .8f, .46102494f};
    float yaw                      = .64f;
    float elevation                = .46f;
    float zoom                     = 1;
    float light                    = 1;
    float grid                     = .22f;
    float clay[3]                  = {.91f, .52f, .32f};
    SearchPicker presets;
    int preset     = 0;
    int selected   = 1;
    bool show_cube = true;
  };

  auto matrix(const std::array<float, 16>& rows) -> XMMATRIX
  {
    return XMMatrixTranspose(XMMATRIX(rows.data()));
  }

  void scene(Studio& studio, ImVec2 origin, ImVec2 size)
  {
    const float sy                 = std::sin(studio.yaw);
    const float cy                 = std::cos(studio.yaw);
    const float se                 = std::sin(studio.elevation);
    const float ce                 = std::cos(studio.elevation);
    const float unit               = std::min(size.x, size.y) * .165f * studio.zoom;
    const float x                  = 2 * unit / size.x;
    const float y                  = 2 * unit / size.y;
    const std::array<float, 16> vp = {
      x * cy,
      0,
      -x * sy,
      0,
      y * sy * se,
      -y * ce,
      y * cy * se,
      0,
      -.01f * sy * ce,
      -.01f * se,
      -.01f * cy * ce,
      .5f,
      0,
      0,
      0,
      1};
    const auto project = [&](XMVECTOR point)
    {
      const auto clip = XMVector3TransformCoord(point, matrix(vp));
      return origin + (ImVec2(XMVectorGetX(clip), XMVectorGetY(clip)) + ImVec2(1, 1)) * size * .5f;
    };
    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(origin, origin + size, true);
    const auto top    = IM_COL32(44, 48, 57, 255);
    const auto bottom = IM_COL32(86, 88, 94, 255);
    draw->AddRectFilledMultiColor(origin, origin + size, top, top, bottom, bottom);
    for (int i = -50; i <= 50; ++i)
    {
      const float weight = studio.grid * (i % 5 == 0 ? 1.f : .45f);
      const auto line    = IM_COL32(196, 203, 218, int(255 * weight));
      const float n      = float(i);
      draw->AddLine(project(XMVectorSet(n, -1, -50, 1)), project(XMVectorSet(n, -1, 50, 1)), line);
      draw->AddLine(project(XMVectorSet(-50, -1, n, 1)), project(XMVectorSet(50, -1, n, 1)), line);
    }

    XMVECTOR corners[8];
    ImVec2 points[8];
    ImVec2 shadows[8];
    const auto model = matrix(studio.world);
    const auto sun = XMVectorSet(studio.direction[0], studio.direction[1], studio.direction[2], 0);
    for (int i = 0; i < 8; ++i)
    {
      const auto local = XMVectorSet(i & 1 ? 1.f : -1.f, i & 2 ? 1.f : -1.f, i & 4 ? 1.f : -1.f, 1);
      corners[i]       = XMVector3TransformCoord(local, model);
      points[i]        = project(corners[i]);
      const float height = (XMVectorGetY(corners[i]) + 1) / std::max(.01f, XMVectorGetY(sun));
      shadows[i]         = project(XMVectorSubtract(corners[i], XMVectorScale(sun, height)));
    }
    constexpr int FACES[][4] = {
      {0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
    const bool mirrored = XMVectorGetX(XMMatrixDeterminant(model)) < 0;
    const auto normal   = [&](const int* face)
    {
      const auto n = XMVector3Normalize(XMVector3Cross(
        XMVectorSubtract(corners[face[1]], corners[face[0]]),
        XMVectorSubtract(corners[face[2]], corners[face[0]])));
      return mirrored ? XMVectorNegate(n) : n;
    };
    for (auto& face : FACES)
    {
      if (
        studio.show_cube && XMVectorGetY(sun) > .01f &&
        XMVectorGetX(XMVector3Dot(normal(face), sun)) > 0)
      {
        draw->AddQuadFilled(
          shadows[face[3]],
          shadows[face[2]],
          shadows[face[1]],
          shadows[face[0]],
          IM_COL32(10, 12, 20, 104));
      }
    }
    const auto eye = XMVectorSet(sy * ce, se, cy * ce, 0);
    for (auto& face : FACES)
    {
      const auto n = normal(face);
      if (!studio.show_cube || XMVectorGetX(XMVector3Dot(n, eye)) <= 0)
      {
        continue;
      }
      const float light =
        (.52f + .79f * std::max(0.f, XMVectorGetX(XMVector3Dot(n, sun)))) * studio.light;
      const auto* rgb = studio.clay;
      const auto fill =
        ImGui::GetColorU32(ImVec4(rgb[0] * light, rgb[1] * light, rgb[2] * light, 1));
      draw->AddQuadFilled(points[face[3]], points[face[2]], points[face[1]], points[face[0]], fill);
      draw->AddQuad(
        points[face[3]],
        points[face[2]],
        points[face[1]],
        points[face[0]],
        IM_COL32(255, 228, 199, 105),
        1);
    }
    draw->PopClipRect();
    const bool navigate = studio.tools.draw(origin, size, size);
    if (studio.selected == 1 && studio.show_cube && studio.tools.show_gizmo)
    {
      studio.tools.gizmo.draw(
        "Cube", origin, size, vp, studio.world, studio.tools.tool, studio.tools.settings);
    } else
    {
      studio.tools.gizmo = {};
    }
    if (navigate && !studio.tools.gizmo.active())
    {
      const auto& io = ImGui::GetIO();
      studio.zoom    = std::clamp(studio.zoom + io.MouseWheel * .08f, .35f, 2.f);
      if (ImGui::IsMouseDragging(ImGuiMouseButton_Middle))
      {
        studio.yaw += io.MouseDelta.x * .008f;
        studio.elevation = std::clamp(studio.elevation + io.MouseDelta.y * .008f, .08f, 1.5f);
      }
    }
  }
}

void draw_gallery()
{
  static Studio studio;
  bool reset = false;
  if (ImGui::BeginMainMenuBar())
  {
    ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(color::AXIS[2]), "\xee\xa7\xbe");
    ImGui::TextUnformatted("RenderLab");
    ImGui::Separator();
    if (ImGui::BeginMenu("Workspace"))
    {
      reset = ImGui::MenuItem("Reset layout");
      if (ImGui::MenuItem("Reset transform"))
      {
        studio.world = Studio{}.world;
      }
      if (ImGui::MenuItem("Reset studio"))
      {
        studio = {};
      }
      ImGui::EndMenu();
    }
    ImGui::TextDisabled("UI kit   /   Studio");
    ImGui::EndMainMenuBar();
  }

  const char* views[]     = {"Viewport"};
  const char* panels[]    = {"Inspector", "Appearance"};
  const char* hierarchy[] = {"Scene Hierarchy"};
  dock_workspace(ImGui::GetID("Gallery"), {views, hierarchy, panels}, reset);

  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {0, 0});
  const bool visible = ImGui::Begin(
    "Viewport", nullptr, ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
  ImGui::PopStyleVar();
  const auto size = ImGui::GetContentRegionAvail();
  if (visible && size.x > 0 && size.y > 0)
  {
    scene(studio, ImGui::GetCursorScreenPos(), size);
  }
  ImGui::End();

  if (ImGui::Begin("Scene Hierarchy"))
  {
    static SceneTree tree;
    const SceneRow rows[] = {
      {0, -1, "Studio", NodeKind::SCENE},
      {1, 0, "Studio cube", NodeKind::MESH, studio.show_cube},
      {2, 0, "Key light", NodeKind::LIGHT},
      {3, 0, "Camera", NodeKind::CAMERA},
    };
    const auto action = tree.draw("studio", rows, studio.selected, false);
    if (action.type == TreeAction::SELECT)
    {
      studio.selected = action.row;
    }
    if (action.type == TreeAction::VISIBILITY)
    {
      studio.show_cube = !studio.show_cube;
    }
  }
  ImGui::End();

  if (ImGui::Begin("Inspector"))
  {
    if (studio.selected == 1)
    {
      if (section("Transform", section_icon::LOCAL, SectionState::EXPANDED))
      {
        transform_input("cube", studio.world);
      }
      if (section("Surface", section_icon::MATERIAL, SectionState::EXPANDED))
      {
        const Choice finishes[] = {
          {"Terracotta", {}, IM_COL32(232, 133, 82, 255), true},
          {"Glacier", {}, IM_COL32(120, 194, 233, 255), true},
          {"Jade", {}, IM_COL32(66, 182, 140, 255), true},
          {"Porcelain", {}, IM_COL32(231, 232, 229, 255), true},
          {"Graphite", {}, IM_COL32(77, 81, 92, 255), true}};
        if (studio.presets.draw("Material", finishes, studio.preset))
        {
          const auto tint = ImGui::ColorConvertU32ToFloat4(finishes[studio.preset].tint);
          studio.clay[0]  = tint.x;
          studio.clay[1]  = tint.y;
          studio.clay[2]  = tint.z;
        }
        color_field("Base color", studio.clay);
      }
    }
    if (studio.selected == 2 && section("Key light", section_icon::LIGHT, SectionState::EXPANDED))
    {
      coordinates("Light direction", studio.direction, CoordinateKind::DIRECTION);
      direction_sphere("sun", studio.direction);
      slider("Intensity", studio.light, .1f, 2.f);
    }
    if (
      (studio.selected == 0 || studio.selected == 3) &&
      section("View", section_icon::WORLD, SectionState::EXPANDED))
    {
      slider("Grid opacity", studio.grid, 0, 1);
      slider("Zoom", studio.zoom, .35f, 2.f);
    }
    if (section("Viewport controls", section_icon::KEYBOARD))
    {
      ImGui::TextDisabled("G   Move     R   Rotate     S   Scale");
      ImGui::TextDisabled("Ctrl   Invert snapping     Esc   Cancel drag");
      switch (studio.tools.tool)
      {
      case Tool::MOVE: ImGui::TextDisabled("Drag a colored square to move in a plane"); break;
      case Tool::ROTATE: ImGui::TextDisabled("Drag a ring to rotate around its axis"); break;
      case Tool::SCALE: ImGui::TextDisabled("Drag the center grip for uniform scale"); break;
      }
      ImGui::TextDisabled("Right-click for the pie menu");
      ImGui::TextDisabled("Middle drag to orbit   /   Scroll to zoom");
    }
  }
  ImGui::End();
  if (ImGui::Begin("Appearance", nullptr, ImGuiWindowFlags_NoFocusOnAppearing))
  {
    if (section("Viewport", section_icon::SETTINGS, SectionState::EXPANDED))
    {
      property("Translucent panels", studio.tools.style.transparent);
      property("Dim inactive icons", studio.tools.style.transparent_icons);
      property("Show gizmo", studio.tools.show_gizmo);
    }
    if (section("GPU timings (sample)", section_icon::LAYERS, SectionState::EXPANDED))
    {
      const PassTiming sample[] = {
        {"GBuffer", 1.04f}, {"Shadows", .67f}, {"Reflections", 2.13f}, {"Tone map", .22f}};
      timing_bars(sample);
    }
  }
  ImGui::End();
}
