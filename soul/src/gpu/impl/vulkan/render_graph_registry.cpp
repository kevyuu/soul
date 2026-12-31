#include "gpu/render_graph_registry.h"
#include "gpu/render_graph.h"
#include "gpu/system.h"

#include "gpu/impl/vulkan/render_graph_execution.h"

namespace soul::gpu
{

  using namespace impl;

  auto RenderGraphRegistry::get_buffer(BufferNodeID buffer_node_id) const -> BufferID
  {
    return execution_->get_buffer_id(buffer_node_id);
  }

  auto RenderGraphRegistry::get_texture(TextureNodeID texture_node_id) const -> TextureID
  {
    return execution_->get_texture_id(texture_node_id);
  }

  auto RenderGraphRegistry::get_tlas(TlasNodeID tlas_node_id) const -> TlasID
  {
    return execution_->get_tlas_id(tlas_node_id);
  }

  auto RenderGraphRegistry::get_pipeline_state(const GraphicPipelineStateDesc& desc)
    -> PipelineStateID
  {
    return system_->request_pipeline_state(desc, render_pass_, sample_count_);
  }

  auto RenderGraphRegistry::get_pipeline_state(const ComputePipelineStateDesc& desc)
    -> PipelineStateID
  {
    return system_->request_pipeline_state(desc);
  }

  auto RenderGraphRegistry::get_srv_descriptor_id(gpu::TextureNodeID node_id)
    -> soulsl::DescriptorID
  {
    return system_->get_srv_descriptor_id(get_texture(node_id));
  }

  auto RenderGraphRegistry::get_uav_descriptor_id(gpu::TextureNodeID node_id)
    -> soulsl::DescriptorID
  {
    return system_->get_uav_descriptor_id(get_texture(node_id));
  }

  auto RenderGraphRegistry::get_ssbo_descriptor_id(gpu::BufferNodeID node_id)
    -> soulsl::DescriptorID
  {
    return system_->get_ssbo_descriptor_id(get_buffer(node_id));
  }

  auto RenderGraphRegistry::get_tlas_descriptor_id(gpu::TlasNodeID node_id) -> soulsl::DescriptorID
  {
    return system_->get_as_descriptor_id(get_tlas(node_id));
  }

  auto RenderGraphRegistry::get_srv_handle(gpu::TextureNodeID node_id) -> SampledImageHandle
  {
    return system_->get_srv_handle(get_texture(node_id));
  }

  auto RenderGraphRegistry::get_uav_handle(gpu::TextureNodeID node_id) -> StorageImageHandle
  {
    return system_->get_uav_handle(get_texture(node_id));
  }

  auto RenderGraphRegistry::get_gpu_address(gpu::BufferNodeID node_id) -> GPUAddress
  {
    return system_->get_gpu_address(get_buffer(node_id));
  }

  auto RenderGraphRegistry::get_tlas_handle(gpu::TlasNodeID node_id) -> TlasHandle
  {
    return system_->get_tlas_handle(get_tlas(node_id));
  }
} // namespace soul::gpu
