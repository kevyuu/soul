#include "editor/pick.shared.hlsl"
#include "scene.hlsl"

[[vk::push_constant]] PickPC pc;

struct PickVertex
{
  float4 position : SV_Position;
  nointerpolation uint id : INSTANCE_ID;
};

PickVertex vs_main([[vk::location(0)]] float3 position : POSITION, uint instance_id : SV_InstanceID)
{
  GPUScene scene = get_buffer<GPUScene>(pc.scene, 0);
  MeshInstance instance = scene.get_mesh_instance(instance_id);
  float4 world = mul(scene.get_world_matrix(instance.matrix_index), float4(position, 1));
  float4 clip = mul(scene.camera_data.proj_view_mat_no_jitter, world);

  // Expand the clicked pixel to the full 1x1 target, preserving depth and winding.
  clip.xy = clip.xy * float2(pc.width, pc.height) + clip.w * float2(pc.offset_x, pc.offset_y);
  PickVertex output;
  output.position = clip;
  output.id = instance.matrix_index + 1; // Zero is the cleared background.
  return output;
}

uint ps_main(PickVertex input) : SV_Target0
{
  return input.id;
}
