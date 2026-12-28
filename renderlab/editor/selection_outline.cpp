#include "editor/selection_outline.h"

#include "render/render_scene.h"
#include "utils/util.h"

#include "editor/outline.shared.hlsl"

namespace renderlab
{
  SelectionOutline::SelectionOutline(NotNull<gpu::System*> gpu)
      : gpu_(gpu),
        depth_program_(util::create_raster_program(gpu, "editor/outline_depth.hlsl"_str)),
        outline_program_(util::create_compute_program(gpu, "editor/outline.hlsl"_str))
  {
  }

  SelectionOutline::~SelectionOutline()
  {
    gpu_->destroy_program(outline_program_);
    gpu_->destroy_program(depth_program_);
  }

  auto SelectionOutline::submit(
    gpu::RenderGraph& graph,
    const RenderScene& scene,
    RenderInstanceId selected,
    gpu::TextureNodeID scene_depth,
    vec2u32 display_size) const -> gpu::TextureNodeID
  {
    const auto size       = scene.get_viewport();
    const auto draw_depth = [&](CompStr name, RenderInstanceId instance)
    {
      const auto depth = graph.create_texture(
        name, gpu::RGTextureDesc::create_d2(gpu::TextureFormat::DEPTH32F, 1, size));
      const gpu::RGDepthStencilAttachmentDesc attachment = {
        .node_id = depth, .clear = true, .clear_value = gpu::ClearValue(vec4f32(0), 1, 0)};
      const auto& pass = graph.add_raster_pass<gpu::BufferNodeID>(
        name,
        gpu::RGRenderTargetDesc(size, attachment),
        [&scene](auto& buffer, auto& builder)
        {
          buffer = scene.build_scene_dependencies(&builder);
          scene.build_rasterize_dependencies(&builder);
        },
        [this, &scene, size, instance](const auto& buffer, auto& registry, auto& commands)
        {
          const OutlineDepthPC pc = {registry.get_ssbo_descriptor_id(buffer)};
          scene.rasterize(
            {
              .push_constant_data = &pc,
              .push_constant_size = sizeof(pc),
              .program_id         = depth_program_,
              .viewport           = {.width = f32(size.x), .height = f32(size.y)},
              .scissor            = {.extent = size},
              .depth_stencil_attachment =
                {
                  .depth_test_enable  = true,
                  .depth_write_enable = true,
                  .depth_compare_op   = gpu::CompareOp::LESS,
                },
              .position_only = true,
              .instance      = instance,
            },
            &registry,
            &commands);
        });
      return pass.get_depth_stencil_attachment_node_id();
    };

    if (scene_depth.is_null())
    {
      scene_depth = draw_depth("Outline scene depth"_str, RenderInstanceId::Null());
    }
    const auto selection = draw_depth("Selected instance depth"_str, selected);
    const auto overlay   = graph.create_texture(
      "Selection outline"_str,
      gpu::RGTextureDesc::create_d2(gpu::TextureFormat::RGBA8, 1, display_size));

    struct Parameters
    {
      gpu::TextureNodeID scene;
      gpu::TextureNodeID selection;
      gpu::TextureNodeID overlay;
    };

    const auto jitter = scene.render_data_cref().current_camera_data.jitter;
    const auto& pass  = graph.add_compute_pass<Parameters>(
      "Outline selected instance"_str,
      [&](Parameters& p, auto& builder)
      {
        p.scene     = builder.add_srv(scene_depth);
        p.selection = builder.add_srv(selection);
        p.overlay   = builder.add_uav(overlay);
      },
      [this, display_size, jitter](const Parameters& p, auto& registry, auto& commands)
      {
        OutlinePC pc = {
          .scene_depth     = registry.get_srv_descriptor_id(p.scene),
          .selection_depth = registry.get_srv_descriptor_id(p.selection),
          .overlay         = registry.get_uav_descriptor_id(p.overlay),
          .jitter_x        = jitter.x,
          .jitter_y        = jitter.y,
        };
        const gpu::ComputePipelineStateDesc pipeline = {.program_id = outline_program_};
        commands.push(
          gpu::RenderCommandDispatch{
            .pipeline_state_id  = registry.get_pipeline_state(pipeline),
            .push_constant_data = &pc,
            .push_constant_size = sizeof(pc),
            .group_count        = {(display_size.x + 7) / 8, (display_size.y + 7) / 8, 1},
          });
      });
    return pass.get_parameter().overlay;
  }
} // namespace renderlab
