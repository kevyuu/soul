#include "soul.slangh"
#include "render_nodes/shadow/shadow_type.hlsl"

#include "render_nodes/common/lighting.hlsl"
#include "render_nodes/common/ray_query.hlsl"

#include "utils/sampling/sample_generator.hlsl"
#include "utils/math.hlsl"

#include "scene.hlsl"
#include "type.shared.hlsl"

groupshared var group_visibility : u32;

[[vk::push_constant]] ShadowPushConstant push_constant;

vec2f32 TexelIndexToUV(vec2u32 index, vec2u32 texture_size)
{
  return vec2f32(index + 0.5) / texture_size;
}

[numthreads(RAY_QUERY_WORK_GROUP_SIZE_X, RAY_QUERY_WORK_GROUP_SIZE_Y, 1)] void cs_main(
  vec3u32 dispatch_thread_id
  : SV_DispatchThreadID, vec3u32 group_id
  : SV_GroupID, u32 group_index
  : SV_GroupIndex)
{
  if (group_index == 0)
  {
    group_visibility = 0;
  }

  AllMemoryBarrierWithGroupSync();

  let scene = *push_constant.gpu_scene;
  let camera_data = scene.camera_data;
  let depth_texture = *push_constant.depth_texture.get();

  let texel_coord = vec2i32(dispatch_thread_id.xy);
  let uv = TexelIndexToUV(texel_coord, get_texture_dimension(depth_texture));
  let load_index = vec3i32(texel_coord, 0);

  let normal_roughness = push_constant.normal_roughness_texture.get().Load(load_index);

  let ndc_depth = depth_texture.Load(load_index).x;
  let n = normal_roughness.xyz * 2.0 - 1.0;

  let inv_proj_view_mat = camera_data.inv_proj_view_mat;
  let world_position = world_position_from_depth(uv, ndc_depth, inv_proj_view_mat);

  let sample_generator = BlueNoiseSampleGenerator::New(
    push_constant.sobol_texture,
    push_constant.scrambling_ranking_texture,
    texel_coord,
    i32(push_constant.num_frames));

  var result = 0u;
  if (ndc_depth != 1.0f && scene.light_count > 0)
  {
    let light_instance = scene.get_light_instance(u32(0));
    let rng_val = sample_generator.sample_2d();
    let ray_sample = sample_sun_light(light_instance, world_position, rng_val);
    result                    = u32(query_visibility(
      scene.get_tlas(), world_position + n * 0.05f, ray_sample.direction, ray_sample.distance));
  }

  InterlockedOr(group_visibility, result << group_index);

  AllMemoryBarrierWithGroupSync();

  if (group_index == 0)
  {
    push_constant.output_texture.get()[group_id.xy] = group_visibility;
  }
}
