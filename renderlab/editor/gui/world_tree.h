#pragma once

#include "handles.h"
#include "scene_tree.h"

namespace renderlab
{
  class EditorStore;

  namespace gui
  {
    class WorldTree
    {
      SceneTree tree_;
      std::vector<SceneRow> rows_;
      std::vector<EntityId> entities_;

    public:
      auto collect(const EditorStore& store) -> int;

      auto rows() const -> std::span<const SceneRow>
      {
        return rows_;
      }

      auto entity(int index) const -> EntityId
      {
        return entities_[index];
      }

      void reveal()
      {
        tree_.reveal();
      }

      void draw(EditorStore& store);
    };
  }
}
