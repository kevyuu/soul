
#include "editor/view.h"

#include "app/gui.h"
#include "editor/gui/widgets.h"
#include "editor/panels/comfy_graph_editor_panel.h"
#include "editor/panels/entity_property_panel.h"
#include "editor/panels/render_pipeline_panel.h"
#include "editor/panels/scene_hierarchy_panel.h"
#include "editor/panels/scene_setting_panel.h"
#include "editor/panels/viewport_panel.h"
#include "editor/store.h"

namespace renderlab
{

  void EditorView::render(NotNull<app::Gui*> gui, NotNull<gpu::RenderGraph*> graph)
  {
    if (!theme_initialized_)
    {
      gui::apply_theme();
      theme_initialized_ = true;
    }
    const bool reset         = menu_bar_.render(gui, scene_hierarchy_panel_.tree());
    const char* views[]      = {ViewportPanel::LABEL.c_str(), ComfyGraphEditorPanel::LABEL.c_str()};
    const char* tree[]       = {SceneHierarchyPanel::LABEL.c_str()};
    const char* inspectors[] = {
      EntityPropertyPanel::LABEL.c_str(),
      RenderPipelinePanel::LABEL.c_str(),
      SceneSettingPanel::LABEL.c_str()};
    gui::dock_workspace(ImGui::GetID("RenderLab workspace"), {views, tree, inspectors}, reset);

    comfy_graph_editor_panel_.on_gui_render(gui);
    viewport_panel_.on_gui_render(gui);
    scene_hierarchy_panel_.on_gui_render(gui);
    entity_property_panel_.on_gui_render(gui);
    render_pipeline_panel_.on_gui_render(gui);
    scene_setting_panel_.on_gui_render(gui);
    menu_bar_.tools.viewer.draw(*store_, *gui, *graph);
  }

} // namespace renderlab
