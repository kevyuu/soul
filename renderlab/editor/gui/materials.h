#pragma once
#include "handles.h"
#include "widgets.h"

namespace renderlab
{
  class EditorStore;

  namespace gui
  {
    class MaterialInspector
    {
      SearchPicker picker_;

    public:
      void draw(EditorStore& store, EntityId entity);
    };
  }
}
