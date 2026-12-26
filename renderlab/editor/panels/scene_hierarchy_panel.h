#pragma once

#include "core/comp_str.h"
#include "editor/gui/world_tree.h"

#include "editor/panel.h"

namespace renderlab
{
  class EditorStore;

  class SceneHierarchyPanel : public EditorPanel
  {
  private:
    NotNull<EditorStore*> store_;
    gui::WorldTree tree_;

  public:
    static constexpr CompStr LABEL = "Scene Hierarchy"_str;

    explicit SceneHierarchyPanel(NotNull<EditorStore*> store);

    auto tree() -> gui::WorldTree& { return tree_; }
    void on_gui_render(NotNull<soul::app::Gui*> gui) override;

    [[nodiscard]]
    auto get_title() const -> CompStr override
    {
      return LABEL;
    }
  };
} // namespace renderlab
