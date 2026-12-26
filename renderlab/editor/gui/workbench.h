#pragma once
#include "app/gui.h"
#include "gpu/render_graph.h"

namespace renderlab
{
  class EditorStore;
}

namespace renderlab::gui
{
  class WorldTree;

  class TextureViewer
  {
    struct Source
    {
      soul::app::Gui::SearchPicker picker;
      std::string name;
      int mip = 0, layer = 0;
    };

    Source a_, b_;
    soul::app::Gui::ImageView view_;
    float exposure_            = 0;
    int channel_               = 0;
    soul::gpu::System* system_ = nullptr;
    soul::gpu::ProgramID program_{};

  public:
    bool open = false, compare = false;
    TextureViewer()                                        = default;
    TextureViewer(const TextureViewer&)                    = delete;
    auto operator=(const TextureViewer&) -> TextureViewer& = delete;
    ~TextureViewer();
    void draw(EditorStore& store, soul::app::Gui& gui, soul::gpu::RenderGraph& graph);
  };

  class Workbench
  {
    soul::app::Gui::Palette palette_;
    bool requested_ = false;

  public:
    TextureViewer viewer;
    void menu(soul::app::Gui& gui, EditorStore& store);
    void commands(
      soul::app::Gui& gui, EditorStore& store, WorldTree& tree, bool& reset, bool& import_scene);
  };
}
