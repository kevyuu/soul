#include "soul.slangh"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/shadow/shadow_type.hlsl"

#include "utils/math.hlsl"
#include "utils/reprojection.hlsl"

#include "scene.hlsl"

[[vk::push_constant]] TemporalDenoisePC push_constant;

groupshared var g_shadow_hit_masks : u32[3][6];
groupshared var g_mean_accumulation : f32[8][24];
groupshared var g_should_denoise : u32;

void populate_cache(ComputeSV sv)
{
  if (sv.local_id.x < 3 && sv.local_id.y < 6)
  {
    let coord = vec2i32(sv.group_id.x, sv.group_id.y * 2) - vec2i32(1, 2) + vec2i32(sv.local_id.xy);

    g_shadow_hit_masks[sv.local_id.x][sv.local_id.y] =
      push_constant.ray_query_result_texture.get().Load(vec3i32(coord, 0)).x;
  }

  AllMemoryBarrierWithGroupSync();
}

f32 unpack_shadow_hit_value(vec2i32 coord, ComputeSV sv)
{
  // Find the global coordinate for the top left corner of the current work group.
  let work_group_start_coord =
    vec2i32(sv.group_id.xy) *
    vec2i32(TEMPORAL_DENOISE_WORK_GROUP_SIZE_X, TEMPORAL_DENOISE_WORK_GROUP_SIZE_Y);

  // Find the global coordinate for the top left corner of the cache.
  let cache_start_coord =
    work_group_start_coord - vec2i32(RAY_QUERY_WORK_GROUP_SIZE_X, RAY_QUERY_WORK_GROUP_SIZE_Y * 2);

  // Compute the local coordinate within the cache for the requested global coordinate.
  let unpacked_cache_coord = coord - cache_start_coord;

  // From the unpacked local coordinate, compute which ray mask the requested hit belongs to.
  // aka the packed local coordinate.
  let packed_cache_coord =
    unpacked_cache_coord / vec2i32(RAY_QUERY_WORK_GROUP_SIZE_X, RAY_QUERY_WORK_GROUP_SIZE_Y);

  // From the packed local coordinate, compute the unpacked local coordinate for the start of the
  // current ray mask.
  let mask_start_coord =
    packed_cache_coord * vec2i32(RAY_QUERY_WORK_GROUP_SIZE_X, RAY_QUERY_WORK_GROUP_SIZE_Y);

  // Find the relative coordinate of the requested sample within the ray mask.
  let relative_mask_coord = unpacked_cache_coord - mask_start_coord;

  // Compute the flattened hit index of the requested sample within the ray mask.
  let hit_index = relative_mask_coord.y * RAY_QUERY_WORK_GROUP_SIZE_X + relative_mask_coord.x;

  // Use the hit index to bit shift the value from the cache and retrieve the requested sample.
  return f32((g_shadow_hit_masks[packed_cache_coord.x][packed_cache_coord.y] >> hit_index) & 1u);
}

f32 horizontal_neighborhood_mean(vec2i32 coord, ComputeSV sv)
{
  var result = 0.0f;

  for (var x = -8; x <= 8; x++)
  {
    result += unpack_shadow_hit_value(vec2i32(coord.x + x, coord.y), sv);
  }

  return result;
}

f32 neighborhood_mean(vec2i32 coord, ComputeSV sv)
{
  let top = horizontal_neighborhood_mean(vec2i32(coord.x, coord.y - 8), sv);
  let middle = horizontal_neighborhood_mean(vec2i32(coord.x, coord.y), sv);
  let bottom = horizontal_neighborhood_mean(vec2i32(coord.x, coord.y + 8), sv);

  g_mean_accumulation[sv.local_id.x][sv.local_id.y]      = top;
  g_mean_accumulation[sv.local_id.x][sv.local_id.y + 8]  = middle;
  g_mean_accumulation[sv.local_id.x][sv.local_id.y + 16] = bottom;

  AllMemoryBarrierWithGroupSync();

  let radius = 8;
  let weight = (f32(radius) * 2.0f + 1.0f) * (f32(radius) * 2.0f + 1.0f);

  var mean = 0.0f;

  for (var y = 0; y <= 16; y++)
  {
    mean += g_mean_accumulation[sv.local_id.x][sv.local_id.y + y];
  }

  return mean / weight;
}

struct TemporalGBuffers
{
  Texture2D normal_roughness;
  Texture2D motion_curve;
  Texture2D<u32> meshid;
  Texture2D depth;
};

struct ReprojectResult
{
  f32 history_output;
  vec2f32 history_moments;
  f32 history_length;
  b8 success;
};

ReprojectResult reproject(
  vec2i32 texel_coord,
  f32 depth,
  vec3f32 camera_pos,
  mat4f32 inv_proj_view_mat,
  mat4f32 prev_inv_proj_view_mat,
  TemporalGBuffers current_gbuffers,
  TemporalGBuffers prev_gbuffers,
  Texture2D history_output_texture,
  Texture2D history_moments_length_texture)
{
  let image_dim = vec2f32(get_texture_dimension(history_output_texture));
  let pixel_center = vec2f32(texel_coord) + vec2f32(0.5f, 0.5f);
  let uv = pixel_center / vec2f32(image_dim);

  let center_normal_roughness = current_gbuffers.normal_roughness.Load(vec3i32(texel_coord, 0));
  let center_motion_curve = current_gbuffers.motion_curve.Load(vec3i32(texel_coord, 0));
  let current_mesh_id = current_gbuffers.meshid.Load(vec3i32(texel_coord, 0));

  let current_motion = center_motion_curve.xy;
  let current_normal = center_normal_roughness.xyz * 2.0 - 1.0;

  let current_pos = world_position_from_depth(uv, depth, inv_proj_view_mat);
  let linear_z = length(current_pos - camera_pos);

  // +0.5 to account for texel center offset
  let history_coord =
    vec2i32(vec2f32(texel_coord) + current_motion.xy * image_dim + vec2f32(0.5f, 0.5f));
  let history_coord_floor = floor(texel_coord.xy) + current_motion.xy * image_dim;
  let history_uv = uv + current_motion.xy;

  var history_output = 0.0f;
  var history_moments = vec2f32(0.0f, 0.0f);
  var history_length = 0.0f;

  var v : b8[4];
  let offset : vec2i32[4] = {vec2i32(0, 0), vec2i32(1, 0), vec2i32(0, 1), vec2i32(1, 1)};

  // check for all 4 taps of the bilinear filter for validity
  var valid = false;
  for (var sample_idx = 0; sample_idx < 4; sample_idx++)
  {
    let loc = vec2i32(history_coord_floor) + offset[sample_idx];

    let sample_normal_roughness = prev_gbuffers.normal_roughness.Load(vec3i32(loc, 0));
    let history_mesh_id = prev_gbuffers.meshid.Load(vec3i32(loc, 0));
    let sample_depth = prev_gbuffers.depth.Load(vec3i32(loc, 0)).r;

    let sample_normal = sample_normal_roughness.xyz * 2.0 - 1.0;

    let sample_pos = world_position_from_depth(history_uv, sample_depth, prev_inv_proj_view_mat);

    v[sample_idx] = is_reprojection_valid(
      history_coord,
      current_pos,
      sample_pos,
      current_normal,
      sample_normal,
      current_mesh_id,
      history_mesh_id,
      linear_z,
      vec2i32(image_dim));

    valid = valid || v[sample_idx];
  }

  if (valid)
  {
    var sumw = 0.0f;
    let x = frac(history_coord_floor.x);
    let y = frac(history_coord_floor.y);

    // bilinear weights
    let w : f32[4] = {(1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y};

    history_output  = 0.0f;
    history_moments = vec2f32(0.0f, 0.0f);

    // perform the actual bilinear interpolation
    for (var sample_idx = 0; sample_idx < 4; sample_idx++)
    {
      let loc = vec2i32(history_coord_floor) + offset[sample_idx];

      if (v[sample_idx])
      {
        history_output += w[sample_idx] * history_output_texture.Load(vec3i32(loc, 0)).r;
        history_moments += w[sample_idx] * history_moments_length_texture.Load(vec3i32(loc, 0)).rg;
        sumw += w[sample_idx];
      }
    }

    // redistribute weights in case not all taps were used
    valid           = (sumw >= 0.01);
    history_output  = valid ? history_output / sumw : 0.0f;
    history_moments = valid ? history_moments / sumw : vec2f32(0.0f, 0.0f);
  }
  if (!valid) // perform cross-bilateral filter in the hope to find some suitable samples somewhere
  {
    var cnt = 0.0;

    // this code performs a binary descision for each tap of the cross-bilateral filter
    let radius = 1;
    for (var yy = -radius; yy <= radius; yy++)
    {
      for (var xx = -radius; xx <= radius; xx++)
      {
        let p = history_coord + vec2i32(xx, yy);

        let prev_normal_roughness = prev_gbuffers.normal_roughness.Load(vec3i32(p, 0));
        let history_mesh_id = prev_gbuffers.meshid.Load(vec3i32(p, 0));
        let sample_depth = prev_gbuffers.depth.Load(vec3i32(p, 0)).r;

        let history_normal = prev_normal_roughness.xyz * 2.0 - 1.0;
        let sample_pos =
          world_position_from_depth(history_uv, sample_depth, prev_inv_proj_view_mat);

        if (is_reprojection_valid(
              history_coord,
              current_pos,
              sample_pos,
              current_normal,
              history_normal,
              current_mesh_id,
              history_mesh_id,
              linear_z,
              vec2i32(image_dim)))
        {
          history_output += history_output_texture.Load(vec3i32(p, 0)).r;
          history_moments += history_moments_length_texture.Load(vec3i32(p, 0)).rg;
          cnt += 1.0f;
        }
      }
    }
    if (cnt > 0)
    {
      valid = true;
      history_output /= cnt;
      history_moments /= cnt;
    }
  }

  if (valid)
  {
    history_length = history_moments_length_texture.Load(vec3i32(history_coord, 0)).b;
  } else
  {
    history_output  = 0.0f;
    history_moments = vec2f32(0.0f, 0.0f);
    history_length  = 0.0f;
  }

  var result : ReprojectResult;
  result.history_output  = history_output;
  result.history_moments = history_moments;
  result.history_length  = history_length;
  result.success         = valid;
  return result;
}

[numthreads(TEMPORAL_DENOISE_WORK_GROUP_SIZE_X, TEMPORAL_DENOISE_WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  let scene = *push_constant.gpu_scene;

  var current_gbuffers : TemporalGBuffers;
  current_gbuffers.normal_roughness =
    push_constant.current_normal_roughness_gbuffer.get();
  current_gbuffers.motion_curve = push_constant.current_motion_curve_gbuffer.get();
  current_gbuffers.meshid       = push_constant.current_meshid_gbuffer.get();
  current_gbuffers.depth        = push_constant.current_depth_gbuffer.get();

  var prev_gbuffers : TemporalGBuffers;
  prev_gbuffers.normal_roughness = push_constant.prev_normal_roughness_gbuffer.get();
  prev_gbuffers.motion_curve     = push_constant.prev_motion_curve_gbuffer.get();
  prev_gbuffers.meshid           = push_constant.prev_meshid_gbuffer.get();
  prev_gbuffers.depth            = push_constant.prev_depth_gbuffer.get();

  let texel_coord = sv.global_id.xy;

  if (sv.local_index == 0)
  {
    g_should_denoise = 0;
  }
  AllMemoryBarrierWithGroupSync();

  populate_cache(sv);

  let mean = neighborhood_mean(texel_coord, sv);
  let depth = current_gbuffers.depth.Load(vec3u32(texel_coord, 0)).r;
  let visibility = unpack_shadow_hit_value(texel_coord, sv);
  var output_visibility_variance : vec2f32 = 0.0f;
  var output_moments : vec2f32 = 0.0f;
  var history_length = 0.0f;

  if (depth != 1.0f)
  {
    output_visibility_variance.x = mean;
    output_moments = vec2f32(mean, mean * mean);

    if (scene.history_valid != 0)
    {
      let result = reproject(
        texel_coord,
        depth,
        scene.camera_data.position,
        scene.camera_data.inv_proj_view_mat,
        scene.prev_camera_data.inv_proj_view_mat,
        current_gbuffers,
        prev_gbuffers,
        push_constant.prev_val_texture.get(),
        push_constant.prev_moment_length_texture.get());

      if (result.success)
      {
        let std_deviation = sqrt(max(mean - mean * mean, 0.0f));
        let nmin = mean - 0.5f * std_deviation;
        let nmax = mean + 0.5f * std_deviation;
        let history_visibility = clamp(result.history_output, nmin, nmax);

        history_length = min(32.0f, result.history_length + 1.0f);
        let weight = 1.0f / (history_length + 1.0f);
        let alpha = max(push_constant.alpha, weight);
        let alpha_moments = max(push_constant.moments_alpha, weight);
        let moments = vec2f32(visibility, visibility * visibility);
        output_moments = lerp(result.history_moments, moments, alpha_moments);
        output_visibility_variance.x = lerp(history_visibility, visibility, alpha);
        output_visibility_variance.y =
          max(0.0f, output_moments.g - output_moments.r * output_moments.r);
      }
    }
  }

  push_constant.output_moment_length_texture.get()[texel_coord] =
    vec4f32(output_moments, history_length, visibility);
  push_constant.output_val_texture.get()[texel_coord] = output_visibility_variance;

  // If all the threads are in shadow, skip the A-Trous filter.
  if (depth != 1.0f && output_visibility_variance.x > 0.0f)
  {
    g_should_denoise = 1;
  }

  AllMemoryBarrierWithGroupSync();

  if (sv.local_index == 0)
  {
    if (g_should_denoise == 1)
    {
      var original_index : u32;
      InterlockedAdd(push_constant.filter_dispatch_arg_buffer.x, 1, original_index);
      push_constant.filter_coords_buffer[original_index] = texel_coord;
    } else
    {
      var original_index : u32;
      InterlockedAdd(push_constant.copy_dispatch_arg_buffer.x, 1, original_index);
      push_constant.copy_coords_buffer[original_index] = texel_coord;
    }
  }
}
