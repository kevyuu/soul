#include "content_browser_panel.h"

namespace renderlab
{
  ContentBrowserPanel::ContentBrowserPanel(NotNull<EditorStore*> store) : properties_(store) {}

  void ContentBrowserPanel::on_gui_render(NotNull<app::Gui*> gui)
  {
    properties_.on_gui_render(gui);
  }
} // namespace renderlab
