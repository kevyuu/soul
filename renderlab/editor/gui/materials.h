#pragma once
#include "app/gui.h"
#include "handles.h"

namespace renderlab
{
  class EditorStore;

  namespace gui
  {
    class MaterialInspector
    {
      soul::app::Gui::SearchPicker picker_;

    public:
      void draw(soul::app::Gui& gui, EditorStore& store, EntityId entity);
    };
  }
}
