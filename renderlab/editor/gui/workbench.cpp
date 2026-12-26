#include "workbench.h"
#include "editor/store.h"
#include "world_tree.h"

namespace renderlab::gui
{
  void Workbench::menu(app::Gui& gui, EditorStore& store)
  {
    if (gui.begin_menu("View"_str))
    {
      requested_ = gui.menu_item("Command palette"_str, "Ctrl+P"_str);
      if (gui.menu_item("Texture viewer"_str, ""_str, viewer.open))
      {
        viewer.open = !viewer.open;
      }
      if (gui.menu_item("Compare outputs"_str, ""_str, viewer.open && viewer.compare))
      {
        viewer.compare = !viewer.open || !viewer.compare;
        viewer.open    = true;
      }
      if (gui.menu_item("Activity"_str, ""_str, store.activity().open))
      {
        store.activity().open = !store.activity().open;
      }
      gui.end_menu();
    }
    if (store.activity().busy() && gui.menu_item("Importing..."_str))
    {
      store.activity().open = true;
    }
  }

  void Workbench::commands(
    app::Gui& gui, EditorStore& store, WorldTree& tree, bool& reset, bool& import_scene)
  {
    const bool open = requested_ || gui.command_palette_requested();
    requested_ = false;
    if (!open && !gui.command_palette_open())
    {
      return;
    }
    std::vector<app::Gui::Command> actions{{"viewer", "Open texture viewer", "Inspect"},
                                           {"compare", "Compare render outputs", "Inspect"},
                                           {"activity", "Show activity", "Window"},
                                           {"reset", "Reset workspace", "Setting"}};
    if (!store.activity().busy())
    {
      actions.push_back({"import", "Import glTF scene", "File"});
    }
    for (auto panel :
         {"Viewport",
          "Scene Hierarchy",
          "Entity Property",
          "Render Pipeline",
          "Scene Setting",
          "Comfy Graph Editor"})
    {
      actions.push_back({panel, panel, "Window"});
    }
    if (store.ready())
    {
      actions.push_back({"jitter", "Toggle camera jitter", "Setting"});
      actions.push_back({"entity", "Create empty entity", "Scene"});
      actions.push_back({"point", "Create point light", "Scene"});
      actions.push_back({"spot", "Create spot light", "Scene"});
      actions.push_back({"sun", "Create directional light", "Scene"});
    }
    const int entity_begin = int(actions.size());
    if (store.ready())
    {
      tree.collect(store);
      for (const auto& row : tree.rows())
      {
        actions.push_back(
          {"entity/" + std::to_string(row.key),
           row.name.empty() ? "Unnamed" : std::string(row.name),
           "Entity"});
      }
    }
    const int chosen = gui.command_palette(palette_, open, actions);
    if (chosen < 0)
    {
      return;
    }
    const auto& key = actions[chosen].key;
    if (chosen >= entity_begin)
    {
      store.select_entity(tree.entity(chosen - entity_begin));
      tree.reveal(gui);
      gui.focus_window("Scene Hierarchy");
    } else if (key == "viewer" || key == "compare")
    {
      viewer.open    = true;
      viewer.compare = key == "compare";
      gui.focus_window("Texture viewer");
    } else if (key == "activity")
    {
      store.activity().open = true;
    } else if (key == "reset")
    {
      reset = true;
    } else if (key == "import")
    {
      import_scene = true;
    } else if (key == "jitter")
    {
      auto setting          = store.get_render_setting();
      setting.enable_jitter = !setting.enable_jitter;
      store.set_render_setting(setting);
      store.activity().notify("Camera jitter", setting.enable_jitter ? "Enabled" : "Disabled");
    } else if (actions[chosen].group == "Window")
    {
      gui.focus_window(key.c_str());
    } else
    {
      if (key == "entity")
      {
        store.create_entity();
      } else if (key == "point")
      {
        store.create_light_entity(LightRadiationType::POINT);
      } else if (key == "spot")
      {
        store.create_light_entity(LightRadiationType::SPOT);
      } else if (key == "sun")
      {
        store.create_light_entity(LightRadiationType::DIRECTIONAL);
      }
      tree.reveal(gui);
      gui.focus_window("Entity Property");
    }
  }
}
