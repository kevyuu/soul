#pragma once

#include "core/not_null.h"
#include "core/path.h"
#include "editor/gui/workbench.h"

using namespace soul;

namespace soul::app
{
  class Gui;
}

namespace renderlab
{
  class EditorStore;

  class MenuBar
  {
  public:
    explicit MenuBar(NotNull<EditorStore*> store);
    gui::Workbench tools;
    auto render(NotNull<app::Gui*> gui, gui::WorldTree& tree) -> bool;

  private:
    NotNull<EditorStore*> store_;
    String gltf_file_path_;
  };
} // namespace renderlab
