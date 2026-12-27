#include "app/app.h"
#include "app/icons.h"
#include "math/matrix.h"

#include <algorithm>
#include <cmath>

namespace soul
{
  auto get_default_allocator() -> memory::Allocator*
  {
    return runtime::get_context_allocator();
  }
}

namespace
{
  using namespace soul;
  using Gui = app::Gui;

  struct Studio
  {
    mat4f32 world     = mat4f32::Identity();
    vec3f32 direction = {-.384f, .8f, .46102494f};
    vec3f32 clay      = {.91f, .52f, .32f};
    f32 yaw           = .64f;
    f32 elevation     = .46f;
    f32 zoom          = 1;
    f32 light         = 1;
    f32 grid          = .22f;
    Gui::SearchPicker presets;
    i32 preset   = 0;
    i32 selected = 1;
    b8 show_cube = true;
  };

  void draw_scene(Gui& gui, Studio& studio, Gui::Viewport& viewport, vec2f32 size)
  {
    const auto origin  = gui.get_cursor_screen_pos();
    const float sy     = std::sin(studio.yaw);
    const float cy     = std::cos(studio.yaw);
    const float se     = std::sin(studio.elevation);
    const float ce     = std::cos(studio.elevation);
    const float unit   = std::min(size.x, size.y) * .165f * studio.zoom;
    const float x      = 2 * unit / size.x;
    const float y      = 2 * unit / size.y;
    const mat4f32 vp   = {x * cy,
                          0.f,
                          -x * sy,
                          0.f,
                          y * sy * se,
                          -y * ce,
                          y * cy * se,
                          0.f,
                          -.01f * sy * ce,
                          -.01f * se,
                          -.01f * cy * ce,
                          .5f,
                          0.f,
                          0.f,
                          0.f,
                          1.f};
    const auto project = [&](vec3f32 point)
    {
      const auto clip = math::transform_point(vp, point);
      return origin + (vec2f32(clip.x, clip.y) + vec2f32(1.f)) * size * .5f;
    };
    gui.fill_vertical_gradient(origin, origin + size, {.17f, .19f, .22f, 1}, {.34f, .35f, .37f, 1});
    for (int i = -50; i <= 50; ++i)
    {
      const float weight = studio.grid * (i % 5 == 0 ? 1.f : .45f);
      const vec4f32 line{.77f, .8f, .85f, weight};
      const float n = float(i);
      gui.draw_line(project({n, -1, -50}), project({n, -1, 50}), line);
      gui.draw_line(project({-50, -1, n}), project({50, -1, n}), line);
    }

    if (studio.show_cube)
    {
      const auto sun = studio.direction;
      vec3f32 corners[8];
      vec2f32 points[8], shadows[8];
      for (int i = 0; i < 8; ++i)
      {
        const vec3f32 local{i & 1 ? 1.f : -1.f, i & 2 ? 1.f : -1.f, i & 4 ? 1.f : -1.f};
        corners[i]         = math::transform_point(studio.world, local);
        points[i]          = project(corners[i]);
        const float height = (corners[i].y + 1) / std::max(.01f, sun.y);
        shadows[i]         = project(corners[i] - sun * height);
      }
      constexpr int FACES[][4] = {
        {0, 4, 6, 2}, {1, 3, 7, 5}, {0, 1, 5, 4}, {2, 6, 7, 3}, {0, 2, 3, 1}, {4, 5, 7, 6}};
      const bool mirrored = math::determinant(studio.world) < 0;
      const auto normal   = [&](const int* face)
      {
        const auto n = math::normalize(
          math::cross(corners[face[1]] - corners[face[0]], corners[face[2]] - corners[face[0]]));
        return mirrored ? -n : n;
      };
      for (auto& face : FACES)
      {
        if (sun.y > .01f && math::dot(normal(face), sun) > 0)
        {
          gui.fill_quad(shadows[face[3]],
                        shadows[face[2]],
                        shadows[face[1]],
                        shadows[face[0]],
                        {.04f, .05f, .08f, .41f});
        }
      }
      const vec3f32 eye{sy * ce, se, cy * ce};
      for (auto& face : FACES)
      {
        const auto n = normal(face);
        if (math::dot(n, eye) <= 0)
        {
          continue;
        }
        const float light = (.52f + .79f * std::max(0.f, math::dot(n, sun))) * studio.light;
        gui.fill_quad(points[face[3]],
                      points[face[2]],
                      points[face[1]],
                      points[face[0]],
                      vec4f32(studio.clay * light, 1.f));
        for (int i = 0; i < 4; ++i)
        {
          gui.draw_line(points[face[i]], points[face[(i + 1) % 4]], {1, .89f, .78f, .41f});
        }
      }
    }

    auto* target     = studio.selected == 1 && studio.show_cube ? &studio.world : nullptr;
    const auto input = gui.viewport_tools(viewport, origin, size, size, vp, target, 1);
    if (input.navigate)
    {
      studio.zoom = std::clamp(studio.zoom + gui.get_mouse_wheel_delta() * .08f, .35f, 2.f);
      if (gui.is_mouse_dragging(app::MouseButton::MIDDLE))
      {
        const auto delta = gui.get_mouse_delta();
        studio.yaw += delta.x * .008f;
        studio.elevation = std::clamp(studio.elevation + delta.y * .008f, .08f, 1.5f);
      }
    }
  }

  void draw_inspector(Gui& gui, Studio& studio)
  {
    if (studio.selected == 1)
    {
      if (gui.section("Transform"_str, ICON_MD_OPEN_WITH, Gui::SectionState::EXPANDED))
      {
        gui.transform_input("cube"_str, &studio.world);
      }
      if (gui.section("Surface"_str, ICON_MD_PALETTE, Gui::SectionState::EXPANDED))
      {
        const Gui::Choice finishes[] = {
          {.label = "Terracotta"_str, .tint = {.91f, .52f, .32f}, .sphere = true},
          {.label = "Glacier"_str, .tint = {.47f, .76f, .91f}, .sphere = true},
          {.label = "Jade"_str, .tint = {.26f, .71f, .55f}, .sphere = true},
          {.label = "Porcelain"_str, .tint = {.91f, .91f, .90f}, .sphere = true},
          {.label = "Graphite"_str, .tint = {.30f, .32f, .36f}, .sphere = true}};
        if (gui.search_picker("Material"_str, studio.presets, finishes, &studio.preset))
        {
          studio.clay = finishes[studio.preset].tint;
        }
        gui.color_field("Base color"_str, &studio.clay);
      }
    } else if (studio.selected == 2)
    {
      if (gui.section("Key light"_str, ICON_MD_LIGHTBULB, Gui::SectionState::EXPANDED))
      {
        gui.direction("Light direction"_str, &studio.direction);
        gui.direction_sphere("sun"_str, &studio.direction);
        gui.slider("Intensity"_str, &studio.light, .1f, 2.f);
      }
    } else if (gui.section("View"_str, ICON_MD_PUBLIC, Gui::SectionState::EXPANDED))
    {
      gui.slider("Grid opacity"_str, &studio.grid, 0.f, 1.f);
      gui.slider("Zoom"_str, &studio.zoom, .35f, 2.f);
    }
    if (gui.section("Viewport controls"_str, ICON_MD_KEYBOARD))
    {
      gui.text_disabled("G   Move     R   Rotate     S   Scale"_str);
      gui.text_disabled("Ctrl   Invert snapping     Esc   Cancel drag"_str);
      gui.text_wrapped(
        "Drag a square to move in a plane, a ring to rotate or the center grip to scale uniformly."_str);
      gui.text_disabled("Right-click for the pie menu"_str);
      gui.text_disabled("Middle drag to orbit   /   Scroll to zoom"_str);
    }
  }

  class GuiSample final : public app::App
  {
    Studio studio_;
    Gui::Viewport viewport_;
    Gui::SceneTree tree_;

  public:
    GuiSample() : App("Soul GUI Studio"_str)
    {
      gui_ref().apply_theme();
    }

    void on_render_frame(NotNull<gpu::RenderGraph*>) override
    {
      auto& gui  = gui_ref();
      bool reset = false;
      if (gui.begin_main_menu_bar())
      {
        gui.text_colored(ICON_MD_VIEW_IN_AR, {.34f, .63f, 1.f, 1.f});
        gui.text("Soul GUI"_str);
        gui.separator();
        if (gui.begin_menu("Workspace"_str))
        {
          reset = gui.menu_item("Reset layout"_str);
          if (gui.menu_item("Reset transform"_str))
          {
            studio_.world = mat4f32::Identity();
          }
          if (gui.menu_item("Reset studio"_str))
          {
            studio_ = {};
            viewport_.reset();
            gui.reveal_selection(tree_);
          }
          gui.end_menu();
        }
        gui.text_disabled("Studio"_str);
        gui.end_main_menu_bar();
      }

      const char* views[]     = {"Viewport"};
      const char* panels[]    = {"Inspector", "Appearance"};
      const char* hierarchy[] = {"Scene Hierarchy"};
      gui.dock_workspace("Studio"_str, {views, hierarchy, panels}, reset);
      if (gui.begin_viewport("Viewport"_str))
      {
        const auto size = gui.get_content_region_avail();
        if (size.x > 0 && size.y > 0)
        {
          draw_scene(gui, studio_, viewport_, size);
        }
      }
      gui.end_window();

      if (gui.begin_window("Scene Hierarchy"_str, {350, 260}))
      {
        const Gui::SceneRow rows[] = {{0, -1, "Studio", Gui::NodeKind::SCENE},
                                      {1, 0, "Studio cube", Gui::NodeKind::MESH, studio_.show_cube},
                                      {2, 0, "Key light", Gui::NodeKind::LIGHT},
                                      {3, 0, "Camera", Gui::NodeKind::CAMERA}};
        const auto action = gui.scene_tree("studio"_str, tree_, rows, studio_.selected, false);
        if (action.type == Gui::TreeAction::SELECT)
        {
          studio_.selected = action.row;
        } else if (action.type == Gui::TreeAction::VISIBILITY)
        {
          studio_.show_cube = !studio_.show_cube;
        }
      }
      gui.end_window();

      if (gui.begin_window("Inspector"_str, {350, 550}))
      {
        draw_inspector(gui, studio_);
      }
      gui.end_window();
      if (gui.begin_window(
            "Appearance"_str, {350, 550}, {}, {Gui::WindowFlag::NO_FOCUS_ON_APPEARING}))
      {
        if (gui.section("Viewport"_str, ICON_MD_SETTINGS, Gui::SectionState::EXPANDED))
        {
          gui.viewport_options(viewport_);
        }
        if (gui.section("GPU timings (sample)"_str, ICON_MD_LAYERS, Gui::SectionState::EXPANDED))
        {
          const Gui::PassTiming sample[] = {
            {"GBuffer", 1.04f}, {"Shadows", .67f}, {"Reflections", 2.13f}, {"Tone map", .22f}};
          gui.timing_bars(sample);
        }
      }
      gui.end_window();
    }
  };
}

auto main() -> int
{
  GuiSample app;
  app.run();
  return 0;
}
