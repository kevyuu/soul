#pragma once

#include "app/gui.h"
#include "handles.h"

namespace renderlab
{
  class EditorStore;

  namespace gui
  {
    using SceneRow = soul::app::Gui::SceneRow;

    class WorldTree
    {
      soul::app::Gui::SceneTree tree_;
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

      void reveal(soul::app::Gui& gui)
      {
        gui.reveal_selection(tree_);
      }

      void draw(soul::app::Gui& gui, EditorStore& store);
    };
  }
}
