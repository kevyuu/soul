#include "soul.slangh"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/ddgi/ddgi.shared.hlsl"

#include "scene.hlsl"
#include "type.shared.hlsl"
#include "utils/constant.hlsl"
#include "utils/math.hlsl"

vec2f32 texel_coord_to_uv(vec2u32 index, vec2u32 texture_size)
{
  return vec2f32(index + 0.5) / texture_size;
}

[[vk::push_constant]] SampleIrradiancePC push_constant;

[numthreads(SAMPLE_IRRADIANCE_WORK_GROUP_SIZE_X, SAMPLE_IRRADIANCE_WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  let scene = *push_constant.gpu_scene;
  let camera_data = scene.camera_data;
  let inv_proj_view_mat = camera_data.inv_proj_view_mat;

  let linear_clamp_sampler = scene.get_linear_clamp_sampler();

  let depth_texture = *push_constant.depth_texture.get();

  let texel_coord = vec2i32(sv.global_id.xy);
  let uv = texel_coord_to_uv(texel_coord, get_texture_dimension(depth_texture));
  let load_index = vec3i32(texel_coord, 0);

  let normal_roughness = push_constant.normal_roughness_texture.get().Load(load_index);

  let ndc_depth = depth_texture.Load(load_index).x;
  let world_normal = normal_roughness.xyz * 2.0 - 1.0;

  let world_position = world_position_from_depth(uv, ndc_depth, inv_proj_view_mat);
  let wo = normalize(camera_data.position - world_position);

  let irradiance = push_constant.ddgi_volume.sample_irradiance(
    world_position,
    world_normal,
    wo,
    linear_clamp_sampler,
    push_constant.irradiance_probe_texture.get(),
    push_constant.depth_probe_texture.get());

  push_constant.output_texture.get()[texel_coord] = vec4f32(irradiance, 1.0f);
}
