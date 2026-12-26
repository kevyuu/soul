# Soul GUI

Link your target to `soul_app` and include [app/gui.h](../gui.h). Pass the application's
`gui_ref()` to each panel during GUI rendering. Use the same `soul::app::Gui` instance for
input, layout and drawing. Soul handles the backend configuration and texture conversions.

The C++ examples below can share one translation unit. Keep the example state objects on
your panel so values, search text and selection survive across frames.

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
      changed |= gui.coordinates("Direction"_str, &light.direction, Gui::CoordinateKind::DIRECTION);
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
- `property` accepts `b8`, `i32` and `f32`. Use `property_text` for a read-only value.
  Both `slider` overloads clamp typed and dragged values to the supplied range.
  The optional float format accepts a numeric format such as `"%.2f"_str`.
- `color_field` edits RGB components in [0, 1]. Hex entry uses the same channels
  without a color space conversion.
- `coordinates` supports position, rotation in degrees, scale and unit direction.
  Use `direction_sphere` for visual aiming. For a row-major affine matrix, use
  `transform_input` or `light_direction_input` with a `mat4f32*`. Give local and
  world transforms separate IDs to keep their rotation and scale state independent.

## Choose a value

Call these controls inside a visible window. Close a dropdown only when it opens.
Keep a separate `SearchPicker` for each searchable field. Selection indexes refer to
the original choices, even when search narrows the list.

```cpp
struct Appearance
{
  i32 mode = 0;
  i32 material = 0;
  Gui::SearchPicker search;
};

void draw_appearance(Gui& gui, Appearance& state)
{
  constexpr CompStr modes[] = {"Solid"_str, "Wireframe"_str};
  if (gui.begin_dropdown("Mode"_str, modes[state.mode]))
  {
    for (i32 i = 0; i < 2; ++i)
    {
      if (gui.dropdown_option(modes[i], state.mode == i))
      {
        state.mode = i;
      }
    }
    gui.end_dropdown();
  }
  const Gui::Choice choices[] = {{"Oak"_str}, {"Copper"_str}, {"Glass"_str}};
  gui.search_picker("Material"_str, state.search, choices, &state.material);
}
```

`Gui::Choice` also accepts a `gpu::TextureID`, RGB tint and sphere preview flag.
For expensive lists, open a dropdown with the current choice and build the list for
`search_results` only inside the open block. Use `segments` for a short row of
mutually exclusive labels.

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
| `Gui::Viewport` | Pair `begin_viewport` with `end_window`. Draw the image, then call `viewport_tools` with its screen origin, displayed size, source resolution and unjittered view-projection matrix. Supply the selected world matrix and stable object ID to enable manipulation. Write back on `transformed` and gate camera input on `navigate`. |
| `Gui::Palette` | Build commands when `command_palette_requested()` or `command_palette_open()` is true, or when your menu requests it. Pass the opening event to `command_palette` and dispatch a nonnegative result by index. Stable command keys preserve recent choices. |
| `Gui::Activity` | Record events with `start`, `finish` and `notify`. Submit `activity_panel` each frame and handle cancel or retry in your application. |
| `Gui::ImageView` | Call `image_interaction` immediately after drawing the image. The state holds zoom, origin, probe and comparison divider position. |

`timing_bars` takes a span of `Gui::PassTiming` entries in milliseconds. The longest pass
sets the scale. An empty span shows a waiting state. The gallery uses sample values.

## Run the standalone gallery and tests

From the repository root with the ImGui submodule initialized, run these commands in
PowerShell with Visual Studio 2022 and the Windows SDK installed.

```powershell
cmake -S soul/src/app/gui -B out/soul-gui -G "Visual Studio 17 2022" -A x64
cmake --build out/soul-gui --config Debug --parallel
ctest --test-dir out/soul-gui -C Debug --output-on-failure
./out/soul-gui/Debug/renderlab_gallery.exe
```

The standalone project exercises the widget implementations without the renderer.
The gallery uses Win32 and Direct3D 11. The headless tests need no graphics device.
For the full editor and the API boundary check, see the [RenderLab guide](../../../../renderlab/editor/gui/README.md).
