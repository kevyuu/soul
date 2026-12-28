#include "asset/asset_registry.h"
#include "editor/store.h"
#include "editor/view.h"
#include "render/render_scene.h"
#include "scene/world.h"

#include "app/app.h"
#include "demo/pica_pica_demo.h"
#include "demo/sponza_demo.h"

#include <cstdio>

namespace soul
{
  auto get_default_allocator() -> memory::Allocator*
  {
    return runtime::get_context_allocator();
  }

} // namespace soul

using namespace soul;

namespace renderlab
{
  class RenderlabApp : public soul::app::App
  {
  private:
#ifdef __linux__
    // Use the bundled scene instead of the Windows-only Sponza asset path.
    PicaPicaDemo demo_;
#else
    SponzaDemo demo_;
#endif
    RenderScene render_scene_;
    AssetRegistry asset_registry_;
    World world_;
    EditorStore editor_store_;
    EditorView editor_view_;

  public:
    RenderlabApp()
        : app::App("Renderlab"_str, true),
          render_scene_(&gpu_system_ref()),
          asset_registry_(&gpu_system_ref(), &render_scene_),
          world_(&asset_registry_),
          editor_store_(&world_, &asset_registry_, &render_scene_),
          editor_view_(&editor_store_)
    {
      editor_store_.import(demo_.asset_path(), true);
    }

  private:
    void on_render_frame(NotNull<gpu::RenderGraph*> render_graph) override
    {
      if (editor_store_.update_import())
      {
        demo_.configure_scene(&world_);
      }
      if (editor_store_.ready())
      {
        asset_registry_.sync_to_render_scene();
        world_.sync_to_render_scene(&render_scene_);
        render_scene_.prepare_frame(render_graph);
        editor_store_.active_render_pipeline_ref().submit_passes(render_graph);
      }
      app::Gui& gui = gui_ref();
      editor_view_.render(&gui, render_graph);
      editor_store_.render_import(gui);
    }
  };
} // namespace renderlab

auto main() -> int
{
  auto app = renderlab::RenderlabApp();
  app.run();
  return 0;
}
