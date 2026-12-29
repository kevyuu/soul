# RenderLab UI kit

RenderLab draws its panels through `soul::app::Gui`. See the [Soul GUI API and examples](../../../soul/src/app/gui/README.md)
for reusable controls, state ownership and GUI Studio sample instructions.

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
- **Loading assets** blocks the editor during glTF imports. **Cancel** requests a stop.
  The screen stays up until the importer finishes or stops.
- **View → Activity** shows the last 32 messages in the current session. It opens automatically
  for warnings and failed imports. Choose **Retry** to restart a failed or cancelled import.
- Right-click a non-root hierarchy row for selection, name copying, rename, mesh visibility
  and applicable parenting or expansion actions. Hover over a row or viewport tool for help.

The viewer submits an editor compute pass only while its window is visible. It discovers
single-sample 2D outputs with supported formats and existing sampled reads, plus the viewport
output. It skips versions overwritten in the same frame. The viewer resolves names to fresh
graph IDs each frame. Both the preview and numeric strip stay on the GPU.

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
- Click a mesh in the viewport to select its nearest visible instance and reveal it in
  **Scene Hierarchy**. Click the background to clear selection. Mesh picks resolve after
  the GPU finishes the frame, so they can take a few frames to appear.
- A two-pixel orange outline follows the selected mesh. Visible edges are solid, and
  edges behind other geometry appear at 35% opacity. The outline appears only in the
  viewport and stays out of exported images.
- Light and inactive camera icons are clickable through geometry. Transform handles take
  priority over icons. Hide gizmos to select a mesh under an icon.
- With an entity selected, use the left rail or hover the viewport and press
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
- The top-right buttons toggle transform handles and scene icons, translucent panel backgrounds
  and dimmed inactive toolbar icons.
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
- In **Scene Setting → Environment map**, click the intensity value to enter a number or drag the track.
- Click **Tint** or a light's **Color** swatch to edit it live. Pick a hue, then drag in the
  saturation and brightness field. Drag or type RGB or HSV values, or paste a six-digit hex
  color. The left swatch restores the original color and the right swatch copies the current
  hex value. Click outside to keep the change or press **Escape** to cancel.
- In **Render Pipeline**, drag a slider or type into the value field beside it. The three-dot
  button in a dock opens its tab menu. Drag that button to move the whole dock.
- Drag tabs and splitters to rearrange the workspace. **Setting → Reset workspace** restores the
  viewport, hierarchy and inspector layout.

## Display size and viewport

Choose **Render Pipeline → Anti-aliasing** to switch modes. TAA and DLAA render at the
display size. DLSS renders at a smaller viewport and upscales before tone mapping.
RenderLab falls back to TAA if the selected NVIDIA mode is unavailable.

| [`RenderScene`](../../render/render_scene.h) query | What it measures in pixels | Use it for |
| --- | --- | --- |
| `get_display_size()` | Requested output image size | Tone mapping, viewport image aspect ratio and picking |
| `get_viewport()` | Internal render size for this frame | G-buffer, lighting, temporal history and converting camera jitter to render pixels |

`RenderScene::set_viewport()` sets the requested display size. During frame preparation
the pipeline chooses the internal viewport and resets temporal history if its size changes.

For example, DLSS Quality can render a 1280×720 viewport for a 1920×1080 display image.
The center of the image is at (960, 540) in display coordinates and (640, 360) in the
G-buffer. The editor panel can scale or letterbox the image. Compute the pointer's UV
relative to the displayed image rectangle, then multiply by the size of the target texture.
[ViewportPicker](../viewport_picker.cpp) takes display pixels.

## Editor integration

[EditorStore](../store.cpp) holds a [`RenderPipeline`](../../render_pipeline.h).
[`HybridRenderPipeline::Create()`](../../hybrid_render_pipeline.h) builds the nodes and
registers the hybrid settings. `RenderPipeline::set_settings()` borrows its argument.
Keep the settings alive at a stable address for the lifetime of the pipeline. The hybrid
pipeline stores them in its anti-aliasing node, so moving the pipeline preserves the binding.

[EditorView](../view.cpp) applies the shared theme and submits the dock layout.
[WorldTree](world_tree.cpp) maps entities to tree rows and applies actions to the scene.
[ViewportPanel](../panels/viewport_panel.cpp) supplies the image rectangle, camera and selected
transform. Render nodes with no controls return false from `has_gui_settings()` so the inspector
can show an empty section.

For selection outlines, a pipeline can supply single-sample camera depth at the internal
render resolution in `RenderData::scene_depth`. Picking uses display coordinates even when
the renderer upscales the image. Use the current `proj_view_mat` and a clear depth of 1.
When this texture is absent, the editor renders scene depth while a visible mesh is selected.

The [GUI tests](../../../test/test_gui.cpp) and [API check](../../../test/check_gui_api.cmake)
run through the repository's CTest project. See the [sample and test instructions](../../../soul/src/app/gui/README.md#run-the-sample-and-tests).
