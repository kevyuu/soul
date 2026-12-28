#include "dlss_node.h"

#include "app/gui.h"
#include "dlss.shared.hlsl"
#include "utils/util.h"

namespace renderlab
{
  DlssNode::DlssNode(NotNull<gpu::System*> system, gpu::Dlss& dlss) : system_(system), dlss_(dlss)
  {
    if (dlss_.available())
    {
      motion_program_ = util::create_compute_program(system, "render_nodes/dlss/motion.hlsl"_str);
      fallback_program_ =
        util::create_compute_program(system, "render_nodes/dlss/fallback.hlsl"_str);
    }
  }

  DlssNode::~DlssNode()
  {
    if (!motion_program_.is_null())
    {
      system_->destroy_program(motion_program_);
    }
    if (!fallback_program_.is_null())
    {
      system_->destroy_program(fallback_program_);
    }
  }

  void DlssNode::on_gui_render(NotNull<app::Gui*> gui)
  {
    if (!dlss_.available())
    {
      gui->text("DLSS unavailable. Using the TAA node."_str);
      return;
    }
    static constexpr CompStr modes[] = {
      "Off"_str, "DLAA"_str, "DLSS Quality"_str, "DLSS Balanced"_str, "DLSS Performance"_str};
    auto index = static_cast<i32>(dlss_.requested_mode());
    if (gui->dropdown("Mode"_str, &index, modes))
    {
      dlss_.request(static_cast<gpu::DlssMode>(index));
    }
    if (dlss_.active())
    {
      gui->text("Camera jitter enabled. TAA bypassed."_str);
    }
  }

  auto DlssNode::submit_pass(
    const RenderScene& scene,
    const RenderConstant&,
    const RenderData& inputs,
    NotNull<gpu::RenderGraph*> graph) -> RenderData
  {
    RenderData outputs;
    if (!dlss_.active())
    {
      outputs.textures.insert(String::From(OUTPUT), inputs.textures[COLOR_INPUT]);
      return outputs;
    }
    const auto size    = scene.get_viewport();
    const auto display = scene.get_display_size();
    const auto& data   = scene.render_data_cref();
    const auto jitter  = data.current_camera_data.jitter;
    const auto motion  = graph->create_texture(
      "DLSS Motion"_str, gpu::RGTextureDesc::create_d2(gpu::TextureFormat::RG16F, 1, size));
    const auto output = graph->create_texture(
      "DLSS Output"_str, gpu::RGTextureDesc::create_d2(gpu::TextureFormat::RGBA16F, 1, display));

    struct Motion
    {
      gpu::TextureNodeID packed, depth, motion;
      gpu::BufferNodeID scene_buffer;
    };

    const auto& motion_pass = graph->add_compute_pass<Motion>(
      "DLSS Motion"_str,
      [&](Motion& p, auto& builder)
      {
        p.packed       = builder.add_srv(inputs.textures[MOTION_INPUT]);
        p.depth        = builder.add_srv(inputs.textures[DEPTH_INPUT]);
        p.motion       = builder.add_uav(motion);
        p.scene_buffer = scene.build_scene_dependencies(&builder);
      },
      [this, size](const Motion& p, auto& registry, auto& commands)
      {
        DlssPC pc = {
          registry.get_srv_descriptor_id(p.packed),
          registry.get_uav_descriptor_id(p.motion),
          registry.get_srv_descriptor_id(p.depth),
          registry.get_ssbo_descriptor_id(p.scene_buffer)};
        const gpu::ComputePipelineStateDesc desc = {.program_id = motion_program_};
        commands.template push<gpu::RenderCommandDispatch>({
          .pipeline_state_id  = registry.get_pipeline_state(desc),
          .push_constant_data = &pc,
          .push_constant_size = sizeof(pc),
          .group_count        = {(size.x + 7) / 8, (size.y + 7) / 8, 1},
        });
      });

    struct Resolve
    {
      gpu::TextureNodeID color, depth, motion, output;
    };

    const auto& resolve = graph->add_compute_pass<Resolve>(
      "DLSS / DLAA"_str,
      [&](Resolve& p, auto& builder)
      {
        p.color  = builder.add_srv(inputs.textures[COLOR_INPUT]);
        p.depth  = builder.add_srv(inputs.textures[DEPTH_INPUT]);
        p.motion = builder.add_srv(motion_pass.get_parameter().motion);
        p.output = builder.add_shader_texture(
          output, {gpu::ShaderStage::COMPUTE}, gpu::ShaderTextureWriteUsage::STORAGE_TRANSFER_DST);
      },
      [this, size, display, jitter, frame = data.num_frames](
        const Resolve& p, auto& registry, auto& commands)
      {
        if (
          commands.evaluate_dlss(
            dlss_,
            {
              .color         = registry.get_texture(p.color),
              .depth         = registry.get_texture(p.depth),
              .motion        = registry.get_texture(p.motion),
              .output        = registry.get_texture(p.output),
              .jitter_pixels = jitter * vec2f32(size.x, size.y),
              .frame         = frame,
            }))
        {
          return;
        }

        DlssPC pc = {
          registry.get_srv_descriptor_id(p.color), registry.get_uav_descriptor_id(p.output)};
        const gpu::ComputePipelineStateDesc desc = {.program_id = fallback_program_};
        commands.template push<gpu::RenderCommandDispatch>({
          .pipeline_state_id  = registry.get_pipeline_state(desc),
          .push_constant_data = &pc,
          .push_constant_size = sizeof(pc),
          .group_count        = {(display.x + 7) / 8, (display.y + 7) / 8, 1},
        });
      });
    outputs.textures.insert(String::From(OUTPUT), resolve.get_parameter().output);
    return outputs;
  }
}
