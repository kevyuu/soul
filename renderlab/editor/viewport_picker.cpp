#include "editor/viewport_picker.h"

#include "editor/store.h"
#include "utils/util.h"

#include "editor/pick.shared.hlsl"

namespace renderlab
{
  ViewportPicker::ViewportPicker(NotNull<gpu::System*> gpu)
      : gpu_(gpu), program_(util::create_raster_program(gpu, "editor/pick.hlsl"_str))
  {
  }

  ViewportPicker::~ViewportPicker()
  {
    cancel();
    gpu_->destroy_program(program_);
  }

  void ViewportPicker::cancel()
  {
    // The GPU system defers destruction until the buffer is no longer in use.
    gpu_->destroy_buffer(readback_);
    readback_ = gpu::BufferID::Null();
    entities_.cleanup();
  }

  void ViewportPicker::resolve(EditorStore& store)
  {
    // begin_frame has waited for this slot's previous use before returning it to us.
    if (readback_.is_null() || gpu_->frame_slot() != frame_slot_)
    {
      return;
    }
    if (selection_revision_ == store.selection_revision())
    {
      u32 id = 0;
      gpu_->read_buffer(readback_, &id, sizeof(id));
      if (id == 0)
      {
        store.select_entity(EntityId::Null());
      } else if (id <= entities_.size())
      {
        const auto entity     = entities_[id - 1];
        const auto renderable = store.world_cref().try_get_renderable(entity);
        if (renderable.is_some() && renderable.some_ref()->visible)
        {
          store.select_entity(entity);
        }
      }
    }
    cancel();
  }

  void ViewportPicker::submit(const EditorStore& store, gpu::RenderGraph& graph, vec2u32 pixel)
  {
    cancel();
    readback_ = gpu_->create_buffer(
      "Viewport pick readback"_str,
      {
        .size          = sizeof(u32),
        .usage_flags   = {gpu::BufferUsage::TRANSFER_DST},
        .queue_flags   = {gpu::QueueType::GRAPHIC},
        .memory_option = gpu::MemoryOption{.required = {gpu::MemoryProperty::HOST_VISIBLE}},
      });
    frame_slot_         = gpu_->frame_slot();
    selection_revision_ = store.selection_revision();
    entities_           = store.world_cref().snapshot_render_entities();

    const auto& scene  = store.render_scene_cref();
    const vec2u32 size = {1, 1};
    const auto color   = graph.create_texture(
      "Viewport ID"_str, gpu::RGTextureDesc::create_d2(gpu::TextureFormat::R32UI, 1, size));
    const auto depth = graph.create_texture(
      "Viewport pick depth"_str,
      gpu::RGTextureDesc::create_d2(gpu::TextureFormat::DEPTH32F, 1, size));
    const gpu::RGRenderTargetDesc target(
      size,
      {.node_id = color, .clear = true, .clear_value = gpu::ClearValue(vec4u32(0), 0, 0)},
      {.node_id = depth, .clear = true, .clear_value = gpu::ClearValue(vec4f32(0), 1, 0)});

    struct Draw
    {
      gpu::BufferNodeID scene;
    };

    const auto& pass = graph.add_raster_pass<Draw>(
      "Pick viewport entity"_str,
      target,
      [&scene](Draw& draw, auto& builder)
      {
        draw.scene = scene.build_scene_dependencies(&builder);
        scene.build_rasterize_dependencies(&builder);
      },
      [this, &scene, pixel](const Draw& draw, auto& registry, auto& commands)
      {
        const auto resolution = scene.get_viewport();
        const PickPC pc       = {
          .scene    = gpu_->get_ssbo_descriptor_id(registry.get_buffer(draw.scene)),
          .width    = f32(resolution.x),
          .height   = f32(resolution.y),
          .offset_x = f32(resolution.x) - 2.f * f32(pixel.x) - 1.f,
          .offset_y = f32(resolution.y) - 2.f * f32(pixel.y) - 1.f,
        };
        scene.rasterize(
          {
            .push_constant_data     = &pc,
            .push_constant_size     = sizeof(pc),
            .program_id             = program_,
            .viewport               = {.width = 1, .height = 1},
            .scissor                = {.extent = {1, 1}},
            .color_attachment_count = 1,
            .depth_stencil_attachment =
              {
                .depth_test_enable  = true,
                .depth_write_enable = true,
                .depth_compare_op   = gpu::CompareOp::LESS,
              },
            .position_only = true,
          },
          &registry,
          &commands);
      });

    struct Readback
    {
      gpu::TextureNodeID src;
      gpu::BufferNodeID dst;
    };

    const auto buffer = graph.import_buffer("Viewport pick readback"_str, readback_);
    graph.add_non_shader_pass<Readback>(
      "Read viewport ID"_str,
      gpu::QueueType::GRAPHIC,
      [&](Readback& copy, auto& builder)
      {
        copy.src = builder.add_src_texture(pass.get_color_attachment_node_id(0));
        copy.dst = builder.add_dst_buffer(buffer);
      },
      [](const Readback& copy, auto& registry, auto& commands)
      {
        commands.push(
          gpu::RenderCommandReadPixel{
            .src_texture = registry.get_texture(copy.src),
            .dst_buffer  = registry.get_buffer(copy.dst),
          });
      });
  }
} // namespace renderlab
