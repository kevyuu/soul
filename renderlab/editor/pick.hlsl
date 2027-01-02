#include "soul.slangh"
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
  let scene = *pc.scene;
  let instance = scene.get_mesh_instance(instance_id);
  let world = mul(scene.get_world_matrix(instance.matrix_index), float4(position, 1));
  var clip = mul(scene.camera_data.proj_view_mat_no_jitter, world);

  clip.xy = clip.xy * float2(pc.width, pc.height) + clip.w * float2(pc.offset_x, pc.offset_y);
  var output : PickVertex;
  output.position = clip;
  output.id = instance.matrix_index + 1;
  return output;
}

uint ps_main(PickVertex input) : SV_Target0
{
  return input.id;
}
