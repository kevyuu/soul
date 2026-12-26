#include "scene_hierarchy_panel.h"

#include "app/gui.h"
#include "app/icons.h"

#include "editor/store.h"
#include "type.h"

namespace renderlab
{
  namespace impl
  {
    void render_entity_tree_node(
      EntityId entity_id, NotNull<EditorStore*> store, NotNull<app::Gui*> gui)
    {
      if (entity_id.is_null() || !store->world_cref().is_alive(entity_id))
      {
        return;
      }
      auto flags = app::Gui::TreeNodeFlags{
        app::Gui::TreeNodeFlag::OPEN_ON_ARROW,
        app::Gui::TreeNodeFlag::OPEN_ON_DOUBLE_CLICK,
        app::Gui::TreeNodeFlag::SPAN_AVAIL_WIDTH,
      };
      if (store->get_selected_entity() == entity_id)
      {
        flags.set(app::Gui::TreeNodeFlag::SELECTED);
      }
      const EntityId first_child = store->world_cref().first_child_of(entity_id);
      const b8 has_any_child     = !first_child.is_null();
      if (!has_any_child)
      {
        flags |= {
          app::Gui::TreeNodeFlag::LEAF,
          app::Gui::TreeNodeFlag::NO_TREE_PUSH_ON_OPEN,
        };
      }
      const StringView entity_name = store->world_cref().entity_name(entity_id);
      const b8 is_node_open        = gui->tree_node(entity_id.to_underlying(), flags, entity_name);
      if (gui->is_item_clicked())
      {
        store->select_entity(entity_id);
      }
      if (is_node_open && has_any_child)
      {
        render_entity_tree_node(first_child, store, gui);
        gui->tree_pop();
      }
      render_entity_tree_node(store->world_cref().next_sibling_of(entity_id), store, gui);
    }
  } // namespace impl

  SceneHierarchyPanel::SceneHierarchyPanel(NotNull<EditorStore*> store) : store_(store) {}

  void SceneHierarchyPanel::on_gui_render(NotNull<app::Gui*> gui)
  {
    if (gui->begin_window(LABEL, vec2f32(1400, 1040), vec2f32(20, 40)))
    {
      gui->input_text(ICON_MD_SEARCH, &search_text_);
      const EntityId selected = store_->get_selected_entity();
      if (!selected.is_null() && selected != store_->world_cref().root_entity_id())
      {
        if (gui->button("Delete Selected"_str))
        {
          store_->destroy_entity(selected);
        }
      }
      impl::render_entity_tree_node(store_->world_cref().root_entity_id(), store_, gui);
    }
    gui->end_window();
  }
} // namespace renderlab
