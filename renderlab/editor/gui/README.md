# RenderLab UI kit

The editor and the standalone gallery use the same Dear ImGui widgets. The gallery has a small
orthographic studio scene, so trying a change doesn't require Vulkan, an imported model or a
running editor.

## Inspection and commands

- **Ctrl+P** or **View → Command palette** searches actions, windows, settings and scene
  entities. Use arrow keys or Tab and Shift+Tab to navigate, Enter to run, or Escape to dismiss. Selecting an
  entity reveals its ancestors and clears hierarchy filters. The last six choices appear first.
- **View → Texture viewer** opens a dockable preview. Search for a pass, isolate a channel,
  adjust exposure or select a mip or array layer when available. Scroll to zoom at the pointer,
  middle-drag to pan and click to pin a pixel. Right-click the image for reset options.
  Depth previews use one minus depth in RGB mode. Integer IDs use hashed colors.
- **View → Compare outputs** compares two live graph outputs with a draggable divider.
  Both images use the same normalized coordinates and the aspect ratio of A. The readout
  shows raw values for A then B before exposure or channel isolation. Float values are rounded
  for display. Unsigned IDs keep all decimal digits.
- **View → Activity** shows glTF import progress, cancel and retry controls, warnings and
  the last 32 messages in the current session. Closing the panel leaves the import running.
- Right-click a non-root hierarchy row for selection, name copying, rename, mesh visibility
  and applicable parenting or expansion actions. Hover over a row or viewport tool for help.

The viewer submits an editor compute pass only while its window is visible. It discovers
single-sample 2D outputs with supported formats and existing sampled reads, plus the viewport
output. It skips versions overwritten in the same frame. The viewer resolves names to fresh
graph IDs each frame. Both the preview and numeric strip stay on the GPU. For other tools,
`tools.h` exposes `Palette`, `Activity`, `ImageView` and `item_help` without a renderer dependency.

## Try it in RenderLab

- In **Scene Hierarchy**, press **Ctrl+F** or click the search field. Filter by name and
  type together. Matching rows keep their ancestors visible. Clear the filters to restore
  the previous expansion state. The target button clears filters and reveals the selection.
- Click the eye to toggle a mesh without selecting it. Click the arrow or double-click a
  branch to expand it. The collapse button closes all branches below the root.
- Select an entity and press **F2**, or right-click it and choose **Rename**. Press
  **Enter** to commit or **Escape** to cancel. Drag a row onto its new parent or onto
  the root to move it up to the top level. Reparenting preserves world placement.
  **Delete** asks for confirmation before removing the entity and its descendants.
- Select an entity in **Scene Hierarchy**. Use the left rail or hover the viewport and press
  **G** to move, **R** to rotate or tap **S** to scale. Holding **S** for 200 ms starts backward
  flight. **Escape** restores the transform at the start of a drag.
- Drag a Move arrow for one axis or a colored square for two. Each square's color identifies
  the fixed axis. For example, blue keeps Z fixed while you move in XY. Edge-on planes hide
  until you orbit the camera. Drag a rotation ring to turn around its axis.
- Choose **World** or **Local** in the top bar for Move and Rotate. Scale always uses local
  axes. Drag an end grip to scale one axis, or drag the center grip right or up to enlarge
  all three axes proportionally.
- Click the magnet to toggle snapping, or choose a step to enable it. Move, Rotate and Scale
  remember separate increments, initially 0.25 scene units, 15 degrees and 10%. Steps are
  relative to the starting transform. Hold **Ctrl** to temporarily invert snapping.
- Right-click the image and click a slice, or hold the right button, drag and release on a slice.
  Click the center or press **Escape** to cancel.
- The top-right buttons toggle the gizmo, translucent panel backgrounds and dimmed inactive icons.
  These are per-viewport settings. They leave the scene pixels and exported images unchanged.
- Under **Local Transform** or **World Transform**, drag a number horizontally or click to
  type. Rotations use degrees. Click a colored axis letter to reset that component, or the
  circular arrow to reset the row. Position and rotation default to zero and scale to one.
- Click the chain beside **Scale** to preserve proportions during numeric edits. Axis resets
  still affect only the chosen axis. Negative scale mirrors an axis. Zero scale is rejected
  because it makes the transform singular.
- For directional and spot lights, **Direction** edits the world-space direction of the light's
  local +Z axis. Enter a component between −1 and 1. The other two adjust to keep a unit vector.
  Click an axis to point along it, click again for its negative, or use the arrows to reverse
  the current direction.
- Drag the gold marker on the light sphere to aim in world space. **+Z** and **−Z** select
  the front or back hemisphere. The readouts show yaw about Y and pitch above the XZ plane.
- Select a mesh and open **Entity Property → Materials**. Choose a submesh slot, then
  search for an existing material or texture. Use ↑/↓ and Enter to choose a result.
  Texture choices come from loaded materials. Color and emissive slots share sRGB maps,
  while normal and metallic/roughness slots share linear maps. Drag between compatible fields.
  Hover a field for a larger preview and hold R, G or B to isolate a color channel.
  The material sphere is a shaded swatch of the base color and texture.
- Texture edits create a local material override for the selected slot. **Restore mesh default**
  removes that override. Changes are in memory for this session.
- Drag a scalar property or the numeric field beside a slider. Hold Shift for one-tenth speed.
  Click to type arithmetic with +, −, * and / (for example, \`1/3\`). Integer fields require
  a whole result. The reset arrow restores the first value shown for that property in this
  session. Right-click the label to reset even when the arrow does not fit.
- In **Scene Setting → EnvMap**, click the intensity value to enter a number or drag the track.
- Click **Tint** or a light's **Color** swatch to edit it live. Pick a hue, then drag in the
  saturation and brightness field. Drag or type RGB or HSV values, or paste a six-digit hex
  color. The left swatch restores the original color and the right swatch copies the current
  hex value. Click outside to keep the change or press **Escape** to cancel.
- In **Render Pipeline**, drag a slider or type into the value field beside it. The three-dot
  button in a dock opens its tab menu. Drag that button to move the whole dock.
- Drag tabs and splitters to rearrange the workspace. **Setting → Reset workspace** restores the
  viewport, hierarchy and inspector layout.

## GPU timing display

\`timing_bars(std::span<const PassTiming>)\` takes measured pass names and durations in
milliseconds. Bars are relative to the slowest pass. An empty span shows a waiting state.
The gallery's **Appearance** tab uses labeled sample values. RenderLab does not collect
or display live GPU timestamps yet.

## Build the gallery and tests

From the repository root with the pinned ImGui submodule initialized, run the following commands
in PowerShell with Visual Studio 2022 and the Windows SDK installed.

```powershell
cmake -S renderlab/editor/gui -B out/gui -G "Visual Studio 17 2022" -A x64
cmake --build out/gui --config Debug --parallel
ctest --test-dir out/gui -C Debug --output-on-failure
./out/gui/Debug/renderlab_gallery.exe
```

The gallery uses Win32 and Direct3D 11. On other platforms the standalone CMake project builds
the widgets and headless tests. The tests drive ImGui input across frames without a graphics
device.

The gallery has a fixed studio hierarchy. Select the cube, light or camera to inspect its
controls, or toggle the cube's eye. Rename, reparent and delete are available in RenderLab.

## Reuse a widget

Include `editor/gui/widgets.h` in an editor panel. RenderLab uses the same ImGui configuration
as Soul, including its texture ID type. Keep that configuration when adding targets.

Wrap a section's contents in `if (gui::section("Light", gui::section_icon::LIGHT))`.
Pass `gui::SectionState::EXPANDED` to start open or `gui::SectionState::EMPTY` to
show a noninteractive header. Render nodes without settings override `has_gui_settings()`
to return false.

Use `if (gui::begin_dropdown("Light Type", preview))` for a labeled dropdown. Inside the
block, call `gui::dropdown_option(name, selected)` for each choice and apply the choice
when it returns true. Finish the block with `gui::end_dropdown()`.

For color properties, pass
`gui::color_field` a label and three RGB floats in the range 0 to 1. The picker maps the
same channels to hex bytes without applying a color space conversion.

Use `gui::property` for float, integer and checkbox rows, and `gui::property_range` for a
slider with a numeric field. For other controls, call `gui::property_label("Grid Step", 11.f)`
immediately before the control and give it a hidden ID such as `"##Grid Step"`. The second argument
specifies the minimum field width in font sizes. In narrower docks the label moves above
the field. Scope repeated names by panel section with `PushID` and `PopID`.

```cpp
if (gui::slider("Intensity##sky", settings.intensity, 0.f, 10.f, "%.3f"))
{
  store_->set_env_map_setting(settings);
}
```

Use a stable label or push an ID for each instance. The slider consumes the available width and
clamps both entry methods. Format strings should contain only the numeric format. For a custom
pie menu, call `ImGui::OpenPopup` on the trigger frame and submit `gui::pie_menu` every frame
under the same ID stack. Use short labels and two to eight items.

For a hierarchy, keep a `gui::SceneTree` instance and supply `gui::SceneRow` entries in
depth-first order. Each entry has a stable key and a parent row index (−1 for roots).
Set `visible` only on rows with a visibility control. Apply the returned action immediately
after drawing, before rebuilding the rows. See `editor/gui/world_tree.cpp` for the World adapter.

Include `editor/gui/coordinates.h` for three-component fields. Pass `gui::coordinates` a label,
a span of three floats and a `gui::CoordinateKind`. For example, a unit vector can use
`gui::coordinates("Light direction", direction, gui::CoordinateKind::DIRECTION)`.
For row-major affine matrices, use `gui::transform_input` or `gui::light_direction_input`.
Scope the widgets by entity ID and give local and world transforms distinct IDs. This keeps
the scale link, mirror signs and equivalent Euler angles independent. An imported reflection
defaults to negative X because the matrix alone cannot identify which axis was mirrored.

Keep one `gui::ViewportTools` per viewport. Draw the image, call `draw` with its screen-space
origin, size and source resolution, then submit the gizmo under the selected entity's ID. Pass
row-major, unjittered projection-view and world matrices. The gizmo uses RenderLab's downward
NDC Y axis and zero-to-one depth. Pass `tools.tool` and `tools.settings` as the last two arguments
of `tools.gizmo.draw`. Write the world matrix back only when it returns true. Gate camera navigation
on the tools' return value and an inactive gizmo.
