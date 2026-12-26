#include "scene_hierarchy_panel.h"

#include "app/gui.h"

#include "editor/store.h"

namespace renderlab
{
  SceneHierarchyPanel::SceneHierarchyPanel(NotNull<EditorStore*> store) : store_(store) {}

  void SceneHierarchyPanel::on_gui_render(NotNull<app::Gui*> gui)
  {
    if (gui->begin_window(LABEL, vec2f32(1400, 1040), vec2f32(20, 40)))
    {
      tree_.draw(*gui, *store_);
    }
    gui->end_window();
  }
} // namespace renderlab
