# Soul GUI

Link your target to `soul_app` and include [app/gui.h](../gui.h). Pass the application's
`gui_ref()` to each panel during GUI rendering. Use the same `soul::app::Gui` instance for
input, layout and drawing. Soul handles the backend configuration and texture conversions.

The C++ examples below can share one translation unit. Keep the example state objects on
your panel so values, search text and selection survive across frames.

## Choose a widget

Use `gui.property(label, &value)` for the default editor. C++ picks the overload from
the pointer type. The widget draws the label and field together, so callers need no
separate `property_label` or type-specific input call.

| Value or intent | Call | Behavior |
| --- | --- | --- |
| `b8` | `gui.property("Enabled"_str, &enabled)` | Checkbox with a clickable label |
| `i32` or `f32` | `gui.property("Intensity"_str, &intensity)` | Drag or type a number or expression |
| `vec3i32` or `vec3f32` | `gui.property("Grid Step"_str, &step)` | Edit X, Y and Z independently |
| Bounded number | `gui.slider("Roughness"_str, &roughness, 0.f, 1.f)` | Track and numeric input share the same limits |
| RGB color | `gui.color_field("Tint"_str, &tint)` | Swatch and color picker |
| Unit vector | `gui.direction("Direction"_str, &direction)` | Adjust the other components to keep unit length |
| Fixed choices | `gui.dropdown("Light Type"_str, &type, names)` | Select an enum value or integer index |

For example, grid spacing, tint and direction can all use `vec3f32`. Choose the widget
according to what the value means. A generic vector property changes only the edited
component. Click an axis letter to restore that component's first
value in the current ID scope. Integer fields accept expressions only when the result
is a whole number.

## Draw an inspector

```cpp
#include "app/gui.h"
#include "app/icons.h"

using namespace soul;
using Gui = soul::app::Gui;

struct LightSettings
{
  b8 enabled = true;
  f32 intensity = 1.f;
  vec3f32 tint = {1.f, 1.f, 1.f};
  vec3f32 direction = {0.f, 0.f, 1.f};
};

auto draw_inspector(Gui& gui, u64 entity, LightSettings& light) -> b8
{
  b8 changed = false;
  if (gui.begin_window("Inspector"_str, {420, 420}))
  {
    gui.push_id(entity);
    if (gui.section("Lighting"_str, ICON_MD_LIGHTBULB, Gui::SectionState::EXPANDED))
    {
      changed |= gui.property("Enabled"_str, &light.enabled);
      changed |= gui.slider("Intensity"_str, &light.intensity, 0.f, 10.f);
      changed |= gui.color_field("Tint"_str, &light.tint);
      changed |= gui.direction("Direction"_str, &light.direction);
    }
    gui.pop_id();
  }
  gui.end_window();
  return changed;
}
```

Always pair `begin_window` with `end_window`, even when the window is collapsed.
The controls write through their pointers and return true on an edit. Using `|=` keeps
drawing the remaining controls after one changes. Use the result to update your model.

- Scope repeated labels with a stable `push_id` and matching `pop_id`. A hidden suffix
  such as `"Intensity##sky"_str` distinguishes controls with the same visible label.
- A section starts collapsed by default. Use `SectionState::EMPTY` for a disabled header
  when there are no controls. Sections need no closing call.
- Use `property_text` for a read-only value.
  Both `slider` overloads clamp typed and dragged values to the supplied range.
  The optional float format accepts a numeric format such as `"%.2f"_str`.
- `color_field` edits RGB components in [0, 1]. Hex entry uses the same channels
  without a color space conversion.
- `coordinates` supports position, rotation in degrees, scale and unit direction.
  Use `direction_sphere` for visual aiming. For a row-major affine matrix, use
  `transform_input` or `light_direction_input` with a `mat4f32*`. Give local and
  world transforms separate IDs to keep their rotation and scale state independent.

## Choose a value

For a zero-based enum ending in `COUNT`, supply a `FlagMap<Enum, CompStr>` in enum
order. For an `i32` index, supply an array or span of `CompStr`. An out-of-range
index shows a placeholder until the user chooses a value. An empty list disables
the dropdown. The return value is true only when the selection changes.

```cpp
enum class LightType { POINT, DIRECTIONAL, SPOT, COUNT };

struct Appearance
{
  LightType type = LightType::POINT;
  i32 mode = 0;
  i32 material = 0;
  vec3f32 step = {1.f, 1.f, 1.f};
  vec3i32 count = {24, 14, 20};
  Gui::SearchPicker search;
};

void draw_appearance(Gui& gui, Appearance& state)
{
  constexpr FlagMap<LightType, CompStr> names = {"Point"_str, "Directional"_str, "Spot"_str};
  constexpr CompStr modes[] = {"Solid"_str, "Wireframe"_str};
  gui.dropdown("Light Type"_str, &state.type, names);
  gui.dropdown("Mode"_str, &state.mode, modes);
  gui.property("Grid Step"_str, &state.step);
  gui.property("Probe Count"_str, &state.count);
  const Gui::Choice choices[] = {{"Oak"_str}, {"Copper"_str}, {"Glass"_str}};
  gui.search_picker("Material"_str, state.search, choices, &state.material);
}
```

Keep a separate `SearchPicker` for each searchable field. Selection indexes refer
to the original choices, even when filtered. `Gui::Choice` also accepts a
`gpu::TextureID`, RGB tint and sphere preview flag.

Use `begin_dropdown` for dynamic options or custom previews. When it returns true,
submit each `dropdown_option` or build a list for `search_results`, then call
`end_dropdown` inside that block. The one-call `dropdown` handles this scope for you.

## Open a pie menu

Open the popup on the trigger frame. Submit the menu every frame in the same ID scope.
Items run clockwise from the top. The result is the chosen index or `-1` while idle,
waiting for input or cancelled.

```cpp
auto draw_actions(Gui& gui) -> i32
{
  constexpr Gui::PieItem items[] = {{"Move"}, {"Rotate"}, {"Scale"}, {"Frame"}};
  if (gui.button("Actions"_str))
  {
    gui.open_popup("Tools"_str);
  }
  return gui.pie_menu("Tools"_str, items);
}
```

## Integrate a workspace

Call `apply_theme()` once after GUI initialization. Each frame, call `dock_workspace`
before drawing the windows. Pass a `Gui::Workspace` with the window names grouped by
viewport, hierarchy and inspector. Pass `reset = true` only on the frame that should
restore the initial layout. See [RenderLab's editor view](../../../../renderlab/editor/view.cpp).

| Persistent state | How to use it |
| --- | --- |
| `Gui::SceneTree` | Pass depth-first `SceneRow` entries to `scene_tree`. Give each a stable key, a parent row index (`-1` for a root) and optional visibility. Apply the returned `TreeAction` before rebuilding the rows. Call `reveal_selection` after an external selection. |
| `Gui::Viewport` | Pair `begin_viewport` with `end_window`. Draw the image, then call `viewport_tools` with its screen origin, displayed size, source resolution and unjittered view-projection matrix. Supply the selected world matrix and stable object ID to enable manipulation. Write back on `transformed` and gate camera input on `navigate`. Pass optional world-space `ViewportIcon` entries for lights and cameras. On `pick`, use `hovered_icon` as an index into the supplied icons or pick scene geometry if it is −1. |
| `Gui::Palette` | Build commands when `command_palette_requested()` or `command_palette_open()` is true, or when your menu requests it. Pass the opening event to `command_palette` and dispatch a nonnegative result by index. Stable command keys preserve recent choices. |
| `Gui::Activity` | Call `start(name, heading)` to block the UI with a progress screen. Submit `activity_panel` each frame and handle cancel or retry in your application. After a cancel request, keep polling until the task stops. Call `finish` to release the UI. Use `open` for history and `notify` for nonblocking messages. |
| `Gui::ImageView` | Call `image_interaction` immediately after drawing the image. The state holds zoom, origin, probe and comparison divider position. |

`timing_bars` takes a span of `Gui::PassTiming` entries in milliseconds. The longest pass
sets the scale. An empty span shows a waiting state.

## Run the sample and tests

[GUI Studio](../../../../sample/gui/gui_sample.cpp) is a Soul application that uses
`app::Gui` and the engine's Vulkan backend. It draws its own scene, so no imported
assets are needed. Follow the [repository build instructions](../../../../README.md)
to configure the project. From the repository root with the Windows Debug preset
configured, run the following commands.

```powershell
$build = "out/build/x64-Debug-MSVC"
cmake --build $build --target gui_sample test_gui
ctest --test-dir $build -R '^(test_gui|renderlab_gui_boundary)$' --output-on-failure
Push-Location "$build/sample/gui"
./gui_sample.exe
Pop-Location
```

Select the cube or light in the hierarchy to edit its properties. Middle-drag to
orbit, scroll to zoom and right-click for the pie menu. The Appearance tab uses
`viewport_options` to edit the same settings as the toolbar and displays sample timings.
The scene uses `draw_line`, `fill_quad` and `fill_vertical_gradient` in screen coordinates
with RGBA colors in [0, 1].

The [widget tests](../../../../test/test_gui.cpp) simulate input across frames without
opening a window or creating a graphics device. The [API check](../../../../test/check_gui_api.cmake)
checks that RenderLab and GUI Studio use the public GUI interface.
