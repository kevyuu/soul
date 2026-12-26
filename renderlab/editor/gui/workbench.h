#pragma once
#include "gpu/render_graph.h"
#include "tools.h"
#include "widgets.h"

namespace soul::app
{
  class Gui;
}

namespace renderlab
{
  class EditorStore;
}

namespace renderlab::gui
{
  class WorldTree;

  class Workbench
  {
    Palette palette_;
    bool requested_ = false;

  public:
    void menu(EditorStore& store);
    void commands(EditorStore& store, WorldTree& tree, bool& reset, bool& import_scene);
  };
}
