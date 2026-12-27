#include "world_tree.h"

#include "editor/store.h"

namespace renderlab::gui
{
  auto WorldTree::collect(const EditorStore& store) -> int
  {
    using NodeKind       = app::Gui::NodeKind;
    const auto selection = store.get_selected_entity();
    int selected         = -1;
    const auto& world    = store.world_cref();
    rows_.clear();
    entities_.clear();

    int parent  = -1;
    auto entity = world.root_entity_id();
    while (!entity.is_null() && world.is_alive(entity))
    {
      const int index = int(rows_.size());
      if (selection == entity)
      {
        selected = index;
      }
      const auto name       = world.entity_name(entity);
      const auto renderable = world.try_get_renderable(entity);
      NodeKind kind         = parent < 0 ? NodeKind::SCENE : NodeKind::GROUP;
      if (world.try_get_camera(entity).is_some())
      {
        kind = NodeKind::CAMERA;
      } else if (world.try_get_light(entity).is_some())
      {
        kind = NodeKind::LIGHT;
      } else if (renderable.is_some())
      {
        kind = NodeKind::MESH;
      }
      SceneRow row{entity.to_underlying(), parent, {name.data(), name.size()}, kind};
      if (renderable.is_some())
      {
        row.visible = renderable.some_ref()->visible;
      }
      rows_.push_back(row);
      entities_.push_back(entity);

      const auto child = world.first_child_of(entity);
      if (!child.is_null())
      {
        parent = index;
        entity = child;
        continue;
      }
      entity = world.next_sibling_of(entity);
      while (entity.is_null() && parent >= 0)
      {
        entity = world.next_sibling_of(entities_[parent]);
        parent = rows_[parent].parent;
      }
    }
    return selected;
  }

  void WorldTree::draw(app::Gui& gui, EditorStore& store)
  {
    using TreeAction   = app::Gui::TreeAction;
    const int selected = collect(store);
    const auto action  = gui.scene_tree("entities"_str, tree_, rows_, selected);
    if (action.type == TreeAction::NONE)
    {
      return;
    }
    const auto target = entities_[action.row];
    switch (action.type)
    {
    case TreeAction::SELECT: store.select_entity(target); break;
    case TreeAction::VISIBILITY:
      store.set_renderable_visible(target, !*rows_[action.row].visible);
      break;
    case TreeAction::REMOVE: store.destroy_entity(target); break;
    case TreeAction::RENAME:
      store.rename_entity(target, StringView(action.name.data(), action.name.size()));
      break;
    case TreeAction::REPARENT: store.reparent_entity(target, entities_[action.parent]); break;
    case TreeAction::NONE: break;
    }
  }
}
