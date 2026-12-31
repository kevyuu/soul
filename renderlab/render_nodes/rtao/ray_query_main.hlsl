#include "soul.slangh"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/rtao/rtao.shared.hlsl"

#include "utils/bnd_sampler.hlsl"
#include "utils/constant.hlsl"
#include "utils/math.hlsl"

#include "scene.hlsl"
#include "type.shared.hlsl"

groupshared var g_ao : u32;

[[vk::push_constant]] RayQueryPC push_constant;

vec2f32 texel_coord_to_uv(vec2u32 index, vec2u32 texture_size)
{
  return vec2f32(index + 0.5) / texture_size;
}

vec2f32 next_sample(vec2i32 coord)
{
  let sobol_tex = *push_constant.sobol_texture.get();
  let scrambling_ranking_tex = *push_constant.scrambling_ranking_texture.get();

  return vec2f32(
    sample_blue_noise(coord, i32(push_constant.num_frames), 0, sobol_tex, scrambling_ranking_tex),
    sample_blue_noise(coord, i32(push_constant.num_frames), 1, sobol_tex, scrambling_ranking_tex));
}

[numthreads(RAY_QUERY_WORK_GROUP_SIZE_X, RAY_QUERY_WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  if (sv.local_index == 0)
  {
    g_ao = 0;
  }

  AllMemoryBarrierWithGroupSync();

  let scene = *push_constant.gpu_scene;
  let camera_data = scene.camera_data;
  let depth_texture = *push_constant.depth_texture.get();

  let texel_coord = vec2i32(sv.global_id.xy);
  let uv = texel_coord_to_uv(texel_coord, get_texture_dimension(depth_texture));
  let load_index = vec3i32(texel_coord, 0);

  let normal_roughness = push_constant.normal_roughness_texture.get().Load(load_index);

  let ndc_depth = depth_texture.Load(load_index).x;
  let n = normal_roughness.xyz * 2.0 - 1.0;

  var result = 0u;
  if (ndc_depth != 1.0f)
  {
    let rng_val = next_sample(texel_coord);

    let inv_proj_view_mat = camera_data.inv_proj_view_mat;
    let world_position = world_position_from_depth(uv, ndc_depth, inv_proj_view_mat);

    let ray_direction = sample_hemisphere_cosine_w(n, rng_val);

    var query : RayQuery<
      RAY_FLAG_CULL_NON_OPAQUE | RAY_FLAG_SKIP_PROCEDURAL_PRIMITIVES |
      RAY_FLAG_ACCEPT_FIRST_HIT_AND_END_SEARCH>;

    var ray_desc : RayDesc;
    ray_desc.Origin    = world_position + (n * push_constant.bias);
    ray_desc.Direction = ray_direction;
    ray_desc.TMin      = 0.001f;
    ray_desc.TMax      = push_constant.ray_max;

    query.TraceRayInline(scene.get_tlas(), 0, 0xff, ray_desc);

    query.Proceed();

    if (query.CommittedStatus() == COMMITTED_NOTHING)
    {
      result = 1;
    }
  }

  InterlockedOr(g_ao, result << sv.local_index);

  AllMemoryBarrierWithGroupSync();

  if (sv.local_index == 0)
  {
    push_constant.output_texture.get()[sv.group_id.xy] = g_ao;
  }
}
