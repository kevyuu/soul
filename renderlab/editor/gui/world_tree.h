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
      void draw(EditorStore& store);
    };
  }
}
