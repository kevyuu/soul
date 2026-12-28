#include "soul.slangh"
#include "render_nodes/common/edge_stopping.hlsl"
#include "render_nodes/shadow/shadow_type.hlsl"

struct ComputeSV
{
  vec3u32 global_id : SV_DispatchThreadID;
  vec3u32 local_id : SV_GroupThreadID;
  vec3u32 group_id : SV_GroupID;
  u32 local_index : SV_GroupIndex;
};

[[vk::push_constant]] FilterTilePC push_constant;

f32 compute_variance_center(vec2i32 texel_coord, Texture2D visibility_texture)
{
  var sum = 0.0f;

  let kernel : f32[2][2] = {{1.0 / 4.0, 1.0 / 8.0}, {1.0 / 8.0, 1.0 / 16.0}};

  let radius = 1;
  for (var yy = -radius; yy <= radius; yy++)
  {
    for (var xx = -radius; xx <= radius; xx++)
    {
      let sample_texel_coord = texel_coord + vec2i32(xx, yy);

      let k = kernel[abs(xx)][abs(yy)];

      sum += visibility_texture.Load(vec3i32(sample_texel_coord, 0)).g * k;
    }
  }

  return sum;
}

[numthreads(FILTER_TILE_WORK_GROUP_SIZE_X, FILTER_TILE_WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  let output_texture = *push_constant.output_texture.get();

  let visibility_texture = *push_constant.visibility_texture.get();
  let gbuffer_normal_roughness = *push_constant.gbuffer_normal_roughness.get();
  let gbuffer_linear_z = *push_constant.gbuffer_linear_z.get();

  let size = vec2i32(get_texture_dimension(gbuffer_linear_z));
  let texel_coord =
    push_constant.filter_coords_buffer[sv.group_id.x] +
    vec2u32(sv.local_id.xy);
  let load_coord = vec3u32(texel_coord, 0);

  let eps_variance = 1e-10;
  let kernel_weights : f32[3] = {1.0, 2.0 / 3.0, 1.0 / 6.0};

  // constant samplers to prevent the compiler from generating code which
  // fetches the sampler descriptor from memory for each texture access
  let center_visibility = visibility_texture.Load(load_coord).rg;

  // variance for direct and indirect, filtered using 3x3 gaussin blur
  let variance = compute_variance_center(texel_coord, visibility_texture);

  let center_normal = gbuffer_normal_roughness.Load(load_coord).xyz * 2.0f - 1.0f;
  let center_linear_z = gbuffer_linear_z.Load(load_coord).rg;

  if (center_linear_z.x < 0.0f)
  {
    output_texture[texel_coord] = center_visibility;
    return;
  }

  let phi_visibility = push_constant.phi_visibility * sqrt(max(0.0, eps_variance + variance));
  let phi_depth =
    push_constant.sigma_depth * max(center_linear_z.y, 1e-8f) * f32(push_constant.step_size);

  // explicitly store/accumulate center pixel with weight 1 to prevent issues
  // with the edge-stopping functions
  var sum_w_visibility = 1.0;
  var sum_visibility = center_visibility;

  for (var yy = -push_constant.radius; yy <= push_constant.radius; yy++)
  {
    for (var xx = -push_constant.radius; xx <= push_constant.radius; xx++)
    {
      let sample_texel_coord : vec2i32 = texel_coord + vec2i32(xx, yy) * push_constant.step_size;
      let sample_load_coord = vec3i32(sample_texel_coord, 0);
      let inside = all(sample_texel_coord >= vec2i32(0, 0)) && all(sample_texel_coord < size);
      let kernel = kernel_weights[abs(xx)] * kernel_weights[abs(yy)];

      if (inside && (xx != 0 || yy != 0)) // skip center pixel, it is already accumulated
      {
        let sample_visibility = visibility_texture.Load(sample_load_coord).rg;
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
          center_visibility.r,
          sample_visibility.r,
          phi_visibility);

        let w_visibility = edge_stopping_weight * kernel;

        sum_w_visibility += w_visibility;
        sum_visibility += vec2f32(w_visibility, w_visibility * w_visibility) * sample_visibility;
      }
    }
  }

  // renormalization is different for variance, check paper for the formula
  var out_visibility =
    sum_visibility / vec2f32(sum_w_visibility, sum_w_visibility * sum_w_visibility);

  // temporal integration
  if (push_constant.power != 0.0f)
  {
    out_visibility.x = pow(out_visibility.x, push_constant.power);
  }

  output_texture[texel_coord] = out_visibility;
}
