#include "soul.slangh"
#include "editor/outline.shared.hlsl"
#include "scene.hlsl"

[[vk::push_constant]] OutlineDepthPC pc;

float4 vs_main([[vk::location(0)]] float3 position : POSITION, uint id : SV_InstanceID) : SV_Position
{
  let scene = *pc.scene;
  let instance = scene.get_mesh_instance(id);
  let world = mul(scene.get_world_matrix(instance.matrix_index), float4(position, 1));
  return mul(scene.camera_data.proj_view_mat, world);
}

void ps_main() {}
