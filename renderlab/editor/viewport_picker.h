#pragma once

#include "gpu/render_graph.h"
#include "handles.h"

namespace renderlab
{
  class EditorStore;

  class ViewportPicker
  {
    NotNull<gpu::System*> gpu_;
    gpu::ProgramID program_;
    gpu::BufferID readback_;
    u32 frame_slot_         = 0;
    u64 selection_revision_ = 0;
    Vector<EntityId> entities_;

  public:
    explicit ViewportPicker(NotNull<gpu::System*> gpu);
    ~ViewportPicker();
    ViewportPicker(const ViewportPicker&)                    = delete;
    auto operator=(const ViewportPicker&) -> ViewportPicker& = delete;

    void submit(const EditorStore& store, gpu::RenderGraph& graph, vec2u32 pixel);
    void resolve(EditorStore& store);
    void cancel();
  };
} // namespace renderlab
