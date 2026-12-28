#pragma once

#include "gpu/render_graph.h"
#include "handles.h"

namespace renderlab
{
  class RenderScene;

  class SelectionOutline
  {
    NotNull<gpu::System*> gpu_;
    gpu::ProgramID depth_program_;
    gpu::ProgramID outline_program_;

  public:
    explicit SelectionOutline(NotNull<gpu::System*> gpu);
    ~SelectionOutline();
    SelectionOutline(const SelectionOutline&)                    = delete;
    auto operator=(const SelectionOutline&) -> SelectionOutline& = delete;

    [[nodiscard]]
    auto submit(
      gpu::RenderGraph& graph,
      const RenderScene& scene,
      RenderInstanceId selected,
      gpu::TextureNodeID scene_depth,
      vec2u32 display_size) const -> gpu::TextureNodeID;
  };
} // namespace renderlab
