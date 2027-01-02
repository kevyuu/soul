#include "soul.slangh"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/common/misc.hlsl"
#include "render_nodes/rt_reflection/rt_reflection.shared.hlsl"

#include "utils/math.hlsl"
#include "utils/reprojection.hlsl"

#include "scene.hlsl"
#include "type.shared.hlsl"

[[vk::push_constant]] TemporalAccumulationPC push_constant;

groupshared var g_should_denoise : u32;

struct NeighborhoodStatistic
{
  vec3f32 mean;
  vec3f32 std_dev;
};

NeighborhoodStatistic calculate_neighborhood_statistic(vec2i32 coord, ComputeSV sv)
{
  var statistic : NeighborhoodStatistic;
  let ray_trace_result_texture = *push_constant.ray_trace_result_texture.get();

  var m1 : vec3f32 = 0.0f;
  var m2 : vec3f32 = 0.0f;

  let radius = 8;
  let weight = (f32(radius) * 2.0f + 1.0f) * (f32(radius) * 2.0f + 1.0f);

  for (var dx = -radius; dx <= radius; dx++)
  {
    for (var dy = -radius; dy <= radius; dy++)
    {
      let sample_coord = coord + vec2i32(dx, dy);
      let sample_color = ray_trace_result_texture.Load(vec3u32(sample_coord, 0)).xyz;

      m1 += sample_color;
      m2 += sample_color * sample_color;
    }
  }

  let mean = m1 / weight;
  let variance = (m2 / weight) - (mean * mean);

  statistic.mean    = mean;
  statistic.std_dev = sqrt(max(variance, 0.01f));

  return statistic;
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
  vec3f32 history_output;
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
  mat4f32 prev_proj_view_mat,
  f32 ray_length,
  TemporalGBuffers current_gbuffers,
  TemporalGBuffers prev_gbuffers,
  Texture2D history_color_variance_texture,
  Texture2D history_moments_texture)
{
  let image_dim = vec2f32(get_texture_dimension(history_color_variance_texture));
  let pixel_center = vec2f32(texel_coord) + vec2f32(0.5f, 0.5f);
  let uv = pixel_center / vec2f32(image_dim);

  let center_normal_roughness = current_gbuffers.normal_roughness.Load(vec3i32(texel_coord, 0));
  let center_motion_curve = current_gbuffers.motion_curve.Load(vec3i32(texel_coord, 0));
  let current_mesh_id = current_gbuffers.meshid.Load(vec3i32(texel_coord, 0));

  let current_motion = center_motion_curve.xy;
  let current_normal = center_normal_roughness.xyz * 2.0 - 1.0;

  let current_pos = world_position_from_depth(uv, depth, inv_proj_view_mat);
  let linear_z = length(current_pos - camera_pos);

  let curvature = center_motion_curve.z;
  let history_uv = uv + current_motion;
  let reprojected_coord = compute_history_coord(
    texel_coord,
    vec2i32(image_dim),
    depth,
    current_motion,
    curvature,
    ray_length,
    camera_pos,
    inv_proj_view_mat,
    prev_proj_view_mat);
  let history_coord = vec2i32(reprojected_coord);

  var history_output : vec3f32 = 0.0f;
  var history_moments : vec2f32 = 0.0f;
  var history_length = 0.0f;

  var v : b8[4];
  let offset : vec2i32[4] = {vec2i32(0, 0), vec2i32(1, 0), vec2i32(0, 1), vec2i32(1, 1)};

  // check for all 4 taps of the bilinear filter for validity
  var valid = false;
  for (var sample_idx = 0; sample_idx < 4; sample_idx++)
  {
    let loc = history_coord + offset[sample_idx];

    let prev_normal_roughness = prev_gbuffers.normal_roughness.Load(vec3i32(loc, 0));
    let history_mesh_id = prev_gbuffers.meshid.Load(vec3i32(loc, 0));
    let prev_depth = prev_gbuffers.depth.Load(vec3i32(loc, 0)).r;

    let history_normal = prev_normal_roughness.xyz * 2.0 - 1.0;

    let history_pos = world_position_from_depth(history_uv, prev_depth, prev_inv_proj_view_mat);

    v[sample_idx] = is_reprojection_valid(
      history_coord,
      current_pos,
      history_pos,
      current_normal,
      history_normal,
      current_mesh_id,
      history_mesh_id,
      linear_z,
      vec2i32(image_dim));

    valid = valid || v[sample_idx];
  }

  if (valid)
  {
    var sumw = 0.0f;
    let x = frac(reprojected_coord.x);
    let y = frac(reprojected_coord.y);

    // bilinear weights
    let w : f32[4] = {(1 - x) * (1 - y), x * (1 - y), (1 - x) * y, x * y};

    history_output  = 0.0f;
    history_moments = vec2f32(0.0f, 0.0f);

    // perform the actual bilinear interpolation
    for (var sample_idx = 0; sample_idx < 4; sample_idx++)
    {
      let loc = history_coord + offset[sample_idx];

      if (v[sample_idx])
      {
        history_output += w[sample_idx] * history_color_variance_texture.Load(vec3i32(loc, 0)).xyz;
        history_moments += w[sample_idx] * history_moments_texture.Load(vec3i32(loc, 0)).xy;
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
        let sample_pos = world_position_from_depth(history_uv, sample_depth, prev_inv_proj_view_mat);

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
          history_output += history_color_variance_texture.Load(vec3i32(p, 0)).xyz;
          history_moments += history_moments_texture.Load(vec3i32(p, 0)).xy;
          cnt += 1.0f;
        }
      }
    }
    if (cnt > 0.0f)
    {
      valid = true;
      history_output /= cnt;
      history_moments /= cnt;
    }
  }

  if (valid)
  {
    history_length = history_moments_texture.Load(vec3i32(history_coord, 0)).z;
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

[numthreads(TEMPORAL_ACCUMULATION_WORK_GROUP_SIZE_X, TEMPORAL_ACCUMULATION_WORK_GROUP_SIZE_Y, 1)] void cs_main(
  ComputeSV sv)
{
  let scene = *push_constant.gpu_scene;
  let camera_data = scene.camera_data;
  let prev_camera_data = scene.prev_camera_data;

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

  g_should_denoise = 0;

  AllMemoryBarrierWithGroupSync();

  let depth = current_gbuffers.depth.Load(vec3u32(texel_coord, 0)).r;

  var output_color_variance : vec4f32 = 0.0f;
  var output_moments : vec4f32 = 0.0f;

  if (depth != 1.0f)
  {
    let color_ray_length =
      push_constant.ray_trace_result_texture.get().Load(vec3u32(texel_coord, 0));
    let color = color_ray_length.xyz;
    let luma = luminance(color);
    var accumulated_color = color;
    var moments = vec2f32(luma, luma * luma);
    var history_length = 1.0f;

    if (scene.history_valid != 0)
    {
      let result = reproject(
        texel_coord,
        depth,
        camera_data.position,
        camera_data.inv_proj_view_mat,
        prev_camera_data.inv_proj_view_mat,
        prev_camera_data.proj_view_mat,
        color_ray_length.w,
        current_gbuffers,
        prev_gbuffers,
        push_constant.prev_color_variance_texture.get(),
        push_constant.prev_moments_texture.get());

      if (result.success)
      {
        let statistic = calculate_neighborhood_statistic(texel_coord, sv);
        let radiance_min = statistic.mean - statistic.std_dev;
        let radiance_max = statistic.mean + statistic.std_dev;
        var history_color = clip_aabb(radiance_min, radiance_max, result.history_output);
        history_color.x = isnan(history_color.x) ? color.x : history_color.x;
        history_color.y = isnan(history_color.y) ? color.y : history_color.y;
        history_color.z = isnan(history_color.z) ? color.z : history_color.z;

        history_length = min(32.0f, result.history_length + 1.0f);
        let alpha = max(push_constant.alpha, 1.0f / history_length);
        let alpha_moments = max(push_constant.moments_alpha, 1.0f / history_length);
        accumulated_color = lerp(history_color, color, alpha);
        moments = lerp(result.history_moments, moments, alpha_moments);
      }
    }

    let variance = max(0.0f, moments.g - moments.r * moments.r);
    output_moments        = vec4f32(moments, history_length, 0.0f);
    output_color_variance = vec4f32(accumulated_color, variance);
  }

  push_constant.output_moments_texture.get()[texel_coord] = output_moments;
  push_constant.output_color_variance_texture.get()[texel_coord] = output_color_variance;

  if (depth != 1.0f)
  {
    let roughness = current_gbuffers.normal_roughness.Load(vec3i32(texel_coord, 0)).w;
    if (roughness >= MIRROR_REFLECTIONS_ROUGHNESS_THRESHOLD)
    {
      g_should_denoise = 1;
    }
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
