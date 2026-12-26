#include "workbench.h"
#include "editor/store.h"
#include "world_tree.h"

namespace renderlab::gui
{
  void Workbench::menu(EditorStore& store)
  {
    if (ImGui::BeginMenu("View"))
    {
      requested_ = ImGui::MenuItem("Command palette", "Ctrl+P");
      ImGui::MenuItem("Texture viewer", nullptr, &viewer.open);
      if (ImGui::MenuItem("Compare outputs", nullptr, viewer.open && viewer.compare))
      {
        viewer.compare = !viewer.open || !viewer.compare;
        viewer.open    = true;
      }
      ImGui::MenuItem("Activity", nullptr, &store.activity().open);
      ImGui::EndMenu();
    }
    if (store.activity().busy() && ImGui::MenuItem("Importing..."))
    {
      store.activity().open = true;
    }
  }

  void Workbench::commands(EditorStore& store, WorldTree& tree, bool& reset, bool& import_scene)
  {
    const auto& io = ImGui::GetIO();
    const bool open =
      requested_ || (io.KeyCtrl && !io.WantTextInput && ImGui::IsKeyPressed(ImGuiKey_P, false) &&
                     !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId));
    requested_ = false;
    if (!open && !ImGui::IsPopupOpen("Quick commands"))
    {
      return;
    }
    std::vector<Command> actions{
      {"viewer", "Open texture viewer", "Inspect"},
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
    const int chosen = palette_.draw(open, actions);
    if (chosen < 0)
    {
      return;
    }
    const auto& key = actions[chosen].key;
    if (chosen >= entity_begin)
    {
      store.select_entity(tree.entity(chosen - entity_begin));
      tree.reveal();
      ImGui::SetWindowFocus("Scene Hierarchy");
    } else if (key == "viewer" || key == "compare")
    {
      viewer.open    = true;
      viewer.compare = key == "compare";
      ImGui::SetWindowFocus("Texture viewer");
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
      ImGui::SetWindowFocus(key.c_str());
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
      tree.reveal();
      ImGui::SetWindowFocus("Entity Property");
    }
  }
}
