#include "soul.slangh"
#include "utils/math.hlsl"

#include "render_nodes/common/edge_stopping.hlsl"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/rt_reflection/rt_reflection.shared.hlsl"

[[vk::push_constant]] FilterTilePC push_constant;

f32 compute_variance_center(vec2i32 texel_coord, Texture2D color_texture)
{
  var sum = 0.0f;

  let kernel : f32[2][2] = {{1.0 / 4.0, 1.0 / 8.0}, {1.0 / 8.0, 1.0 / 16.0}};

  let radius = 1;
  for (var yy = -radius; yy <= radius; yy++)
  {
    for (var xx = -radius; xx <= radius; xx++)
    {
      let p = texel_coord + vec2i32(xx, yy);

      let k = kernel[abs(xx)][abs(yy)];

      sum += color_texture.Load(vec3i32(p, 0)).w * k;
    }
  }

  return sum;
}

[numthreads(FILTER_TILE_WORK_GROUP_SIZE_X, FILTER_TILE_WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  let output_texture = *push_constant.output_texture.get();

  let color_texture = *push_constant.color_texture.get();
  let gbuffer_normal_roughness = *push_constant.gbuffer_normal_roughness.get();
  let gbuffer_linear_z = *push_constant.gbuffer_linear_z.get();
  let moments_texture = *push_constant.moments_texture.get();

  let size = vec2i32(get_texture_dimension(gbuffer_linear_z));
  let texel_coord =
    push_constant.filter_coords_buffer[sv.group_id.x] +
    vec2u32(sv.local_id.xy);
  let load_coord = vec3u32(texel_coord, 0);

  // constant samplers to prevent the compiler from generating code which
  // fetches the sampler descriptor from memory for each texture access
  let center_color = color_texture.Load(load_coord);
  let center_color_luma = luminance(center_color.xyz);

  let center_normal = gbuffer_normal_roughness.Load(load_coord).xyz * 2.0f - 1.0f;
  let center_linear_z = gbuffer_linear_z.Load(load_coord).rg;

  if (center_linear_z.x < 0.0f)
  {
    output_texture[texel_coord] = center_color;
    return;
  }

  let center_moments_length = moments_texture.Load(load_coord).xyz;
  var variance = 0.0f;
  if (center_moments_length.z < 4)
  {
    variance = compute_fallback_variance(
      texel_coord,
      moments_texture,
      color_texture,
      gbuffer_normal_roughness,
      gbuffer_linear_z,
      center_moments_length,
      center_color_luma,
      center_normal,
      center_linear_z);
  } else
  {
    variance = compute_variance_center(texel_coord, color_texture);
  }

  let eps_variance = 1e-10;
  let phi_depth =
    push_constant.sigma_depth * max(center_linear_z.y, 1e-8f) * f32(push_constant.step_size);
  // variance for direct and indirect, filtered using 3x3 gaussin blur
  let phi_color = push_constant.phi_color * sqrt(max(0.0, eps_variance + variance));
  let kernel_weights : f32[3] = {1.0, 2.0 / 3.0, 1.0 / 6.0};

  // explicitly store/accumulate center pixel with weight 1 to prevent issues
  // with the edge-stopping functions
  var sum_weight = 1.0;
  var sum_color = center_color;

  for (var yy = -push_constant.radius; yy <= push_constant.radius; yy++)
  {
    for (var xx = -push_constant.radius; xx <= push_constant.radius; xx++)
    {
      let p : vec2i32 = texel_coord + vec2i32(xx, yy) * push_constant.step_size;
      let sample_load_coord = vec3i32(p, 0);
      let inside = all(p >= vec2i32(0, 0)) && all(p < size);
      let kernel = kernel_weights[abs(xx)] * kernel_weights[abs(yy)];

      if (inside && (xx != 0 || yy != 0)) // skip center pixel, it is already accumulated
      {
        let sample_color = color_texture.Load(sample_load_coord);
        let sample_color_luma = luminance(sample_color.xyz);

        let sample_normal = gbuffer_normal_roughness.Load(sample_load_coord).xyz * 2.0f - 1.0f;
        let sample_linear_z = gbuffer_linear_z.Load(sample_load_coord).r;

        // compute the edge-stopping functions
        let edge_stopping_weight = compute_edge_stopping_weight(
          center_linear_z.x,
          sample_linear_z,
          phi_depth * length(vec2f32(xx, yy)),
          center_normal,
          sample_normal,
          push_constant.phi_normal,
          center_color_luma,
          sample_color_luma,
          phi_color);

        let weight = edge_stopping_weight * kernel;

        sum_weight += weight;
        sum_color +=
          vec4f32(weight, weight, weight, weight * weight) * sample_color;
      }
    }
  }

  // renormalization is different for variance, check paper for the formula
  let out_color = sum_color / vec4f32(sum_weight, sum_weight, sum_weight, sum_weight * sum_weight);

  output_texture[texel_coord] = out_color;
}
