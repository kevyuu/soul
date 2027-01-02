#include "soul.slangh"
#include "render_nodes/common/color.hlsl"
#include "render_nodes/common/sv.hlsl"

#include "render_nodes/ddgi/ddgi.shared.hlsl"

#define CACHE_SIZE 64

groupshared var g_dir_dist : vec4f32[CACHE_SIZE];
groupshared var g_radiance : vec3f32[CACHE_SIZE];

[[vk::push_constant]] ProbeUpdatePC push_constant;

void populate_cache(i32 probe_index, u32 ray_offset, u32 num_rays, ComputeSV sv)
{
  if (sv.local_index < num_rays)
  {
    let trace_map_texel_id = vec2i32(ray_offset + u32(sv.local_index), probe_index);
    let trace_map_load_id = vec3i32(trace_map_texel_id, 0);
    g_dir_dist[sv.local_index] = push_constant.ray_dir_dist_texture.get().Load(trace_map_load_id);
    g_radiance[sv.local_index] =
      push_constant.ray_radiance_texture.get().Load(trace_map_load_id).xyz;
  }
}

struct GatherResult
{
  vec3f32 total_irradiance;
  f32 total_irradiance_weight;
  vec2f32 total_depth_moment;
  f32 total_depth_moment_weight;
};

void gather_rays(vec2i32 probe_map_texel_id, u32 num_rays, inout GatherResult result)
{
  let energy_conservation = 0.95f;
  let ddgi = push_constant.ddgi_volume;

  // For each ray
  for (var ray_index = 0; ray_index < num_rays; ++ray_index)
  {
    let ray_dir_dist = g_dir_dist[ray_index];
    let ray_dir = ray_dir_dist.xyz;
    var ray_dist = min(ddgi.max_depth, ray_dir_dist.w - 0.01f);

    // Detect misses and force depth
    if (ray_dist == -1.0f)
    {
      ray_dist = ddgi.max_depth;
    }

    let ray_irradiance = g_radiance[ray_index] * energy_conservation;

    let texel_direction =
      ndir_from_oct_snorm(ddgi.oct_snorm_from_probe_map_texel_id(probe_map_texel_id));

    let depth_moment_weight = pow(max(0.0, dot(texel_direction, ray_dir)), ddgi.depth_sharpness);
    let irradiance_weight = max(0.0, dot(texel_direction, ray_dir));

    if (depth_moment_weight >= FLT_EPSILON)
    {
      result.total_depth_moment +=
        vec2f32(ray_dist * depth_moment_weight, square(ray_dist) * depth_moment_weight);
      result.total_depth_moment_weight += depth_moment_weight;
    }

    result.total_irradiance += vec3f32(ray_irradiance * irradiance_weight);
    result.total_irradiance_weight += irradiance_weight;
  }
}

vec3f32 tonemap(vec3f32 x)
{
  return x / (x + vec3f32(1.0f, 1.0f, 1.0f));
}

vec3f32 inverse_tonemap(vec3f32 x)
{
  let divisor = max(vec3f32(1.0f, 1.0f, 1.0f) - x, vec3f32(FLT_EPSILON, FLT_EPSILON, FLT_EPSILON));
  return x / divisor;
}

vec3f32 mix_irradiance(vec3f32 current_irradiance, vec3f32 history_irradiance)
{
  // return lerp(current_irradiance, history_irradiance, push_constant.ddgi_volume.hysteresis);
  
  let perceptual_irradiance = pow(current_irradiance, 1 / GAMMA_IRRADIANCE);
  return lerp(perceptual_irradiance, history_irradiance, push_constant.ddgi_volume.hysteresis);
}

[numthreads(PROBE_UPDATE_WORK_GROUP_SIZE_X, PROBE_UPDATE_WORK_GROUP_SIZE_Y, 1)] void cs_main(
  ComputeSV sv)
{
  let probe_map_texel_id =
    vec2i32(sv.global_id.xy) + (vec2i32(sv.group_id.xy) * vec2i32(2, 2)) + vec2i32(2, 2);
  let ddgi = push_constant.ddgi_volume;
  let probe_index = ddgi.probe_index_from_probe_map_coord(probe_map_texel_id);

  var result : GatherResult;
  result.total_irradiance          = 0.0f;
  result.total_irradiance_weight   = 0.0f;
  result.total_depth_moment        = vec2f32(0, 0);
  result.total_depth_moment_weight = 0.0f;

  var remaining_rays = u32(ddgi.rays_per_probe);
  var ray_offset = 0u;

  while (remaining_rays > 0)
  {
    let num_rays = min(CACHE_SIZE, remaining_rays);

    populate_cache(probe_index, ray_offset, num_rays, sv);

    AllMemoryBarrierWithGroupSync();

    gather_rays(probe_map_texel_id, num_rays, result);

    AllMemoryBarrierWithGroupSync();

    remaining_rays -= num_rays;
    ray_offset += num_rays;
  }

  var irradiance_result = result.total_irradiance;
  if (result.total_irradiance_weight > FLT_EPSILON)
  {
    irradiance_result /= result.total_irradiance_weight;
  }

  var depth_moment_result = result.total_depth_moment;
  if (result.total_depth_moment_weight > FLT_EPSILON)
  {
    depth_moment_result /= result.total_depth_moment_weight;
  }

  if (push_constant.frame_counter != 0)
  {
    let probe_map_load_id = vec3i32(probe_map_texel_id, 0);

    let history_irradiance =
      push_constant.history_irradiance_probe_texture.get().Load(probe_map_load_id).xyz;
    let history_depth_moment =
      push_constant.history_depth_probe_texture.get().Load(probe_map_load_id).xy;

    irradiance_result   = mix_irradiance(irradiance_result, history_irradiance);
    depth_moment_result = lerp(depth_moment_result, history_depth_moment, ddgi.hysteresis);
  }

  push_constant.irradiance_probe_texture.get()[probe_map_texel_id] =
    vec4f32(irradiance_result, 0.0f);
  push_constant.depth_probe_texture.get()[probe_map_texel_id] = depth_moment_result;
}
