#pragma once

#include "core/comp_str.h"
#include "editor/panels/entity_property_panel.h"

namespace renderlab
{
  class EditorStore;

  class ContentBrowserPanel : public EditorPanel
  {
  private:
    EntityPropertyPanel properties_;

  public:
    static constexpr CompStr LABEL = "Entity Property"_str;

    explicit ContentBrowserPanel(NotNull<EditorStore*> store);

    void on_gui_render(NotNull<soul::app::Gui*> gui) override;

    [[nodiscard]]
    auto get_title() const -> CompStr override
    {
      return LABEL;
    }
  };
} // namespace renderlab
