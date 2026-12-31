#include "soul.slangh"
#include "render_nodes/ddgi/ddgi.shared.hlsl"
#include "scene.hlsl"

#include "math/matrix.hlsl"

[[vk::push_constant]] RayOverlayPC push_constant;

struct VsInput
{
  [[vk::location(0)]] vec3f32 position : position;
  u32 instance_id : SV_VulkanInstanceID;
};

struct VsOutput
{
  vec4f32 position : SV_POSITION;
  vec3f32 color : COLOR;
};

[shader("vertex")] VsOutput vs_main(VsInput input)
{
  let probe_index = push_constant.probe_index;
  let ray_index = input.instance_id;
  let probe_position = push_constant.ddgi_volume.position_from_probe_index(probe_index);

  let pixel_id = vec2i32(ray_index, probe_index);
  let load_id = vec3i32(pixel_id, 0);
  let direction_depth = push_constant.ray_dir_dist_texture.get().Load(load_id);
  let ray_direction = direction_depth.xyz;

  let rotation_mat = math::orthonormal_basis(ray_direction);
  let translation_mat = math::translate_identity(probe_position);
  let scale_mat = math::scale_identity(vec3f32(0.004, 0.004, direction_depth.w));
  let model_mat = mul(translation_mat, mul(rotation_mat, scale_mat));

  // make cube z start at 0 so, ray will shoot from probe center
  let vertex = input.position + vec3f32(0, 0, 0.5f);

  let world_position = mul(model_mat, vec4f32(vertex, 1)).xyz;

  var output : VsOutput;
  output.position = mul(
    push_constant.gpu_scene.camera_data.proj_view_mat_no_jitter, vec4f32(world_position, 1.0f));
  output.color = push_constant.irradiance_texture.get().Load(load_id).xyz;
  return output;
}

struct PsOutput
{
  [[vk::location(0)]] vec4f32 color : SV_Target;
};

[shader("pixel")] PsOutput ps_main(VsOutput input)
{
  var output : PsOutput;
  output.color = vec4f32(vec3f32(1, 0, 0), 1);
  return output;
}
