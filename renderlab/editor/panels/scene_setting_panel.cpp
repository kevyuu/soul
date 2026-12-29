#include "scene_setting_panel.h"

#include "app/gui.h"

#include "editor/store.h"
#include "type.h"

namespace renderlab
{
  SceneSettingPanel::SceneSettingPanel(NotNull<EditorStore*> store) : store_(store) {}

  void SceneSettingPanel::on_gui_render(NotNull<app::Gui*> gui)
  {
    if (gui->begin_window(LABEL, vec2f32(1400, 1040), vec2f32(20, 40)))
    {
      gui->separator_text("Environment map"_str);
      auto setting = store_->get_env_map_setting();
      auto changed = gui->slider("Intensity"_str, &setting.intensity, 0.f, 10.f);
      changed |= gui->color_field("Tint"_str, &setting.tint);
      if (changed)
      {
        store_->set_env_map_setting(setting);
      }
    }
    gui->end_window();
  }
} // namespace renderlab
