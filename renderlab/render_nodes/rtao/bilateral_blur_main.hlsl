#include "soul.slangh"
#include "render_nodes/common/edge_stopping.hlsl"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/rtao/rtao.shared.hlsl"

#include "utils/math.hlsl"

#define GAUSS_BLUR_DEVIATION 1.5

[[vk::push_constant]] BilateralBlurPC push_constant;

[numthreads(BILATERAL_BLUR_WORK_GROUP_SIZE_X, BILATERAL_BLUR_WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  let output_texture = *push_constant.output_texture.get();

  let gbuffer_normal_roughness = *push_constant.gbuffer_normal_roughness.get();
  let gbuffer_depth = *push_constant.gbuffer_depth.get();
  let ao_input_texture = *push_constant.ao_input_texture.get();

  let texel_coord =
    push_constant.filter_coords_buffer[sv.group_id.x] +
    vec2u32(sv.local_id.xy);
  let load_coord = vec3u32(texel_coord, 0);

  let depth = gbuffer_depth.Load(load_coord).r;
  if (depth == 1.0f)
  {
    output_texture[texel_coord] = vec2f32(1.0, 1.0);
    return;
  }

  let deviation = f32(push_constant.radius) / GAUSS_BLUR_DEVIATION;

  let ao = ao_input_texture.Load(load_coord).r;
  var total_ao = ao;
  var total_weight = 1.0f;

  let center_normal = gbuffer_normal_roughness.Load(load_coord).rgb * 2.0 - 1.0;

  let radius = push_constant.radius;

  for (var i = -radius; i <= radius; i++)
  {
    if (i == 0)
    {
      continue;
    }

    let sample_coord : vec2i32 = texel_coord + push_constant.direction * vec2i32(i, i);
    let sample_load_coord = vec3i32(sample_coord, 0);
    let sample_depth = gbuffer_depth.Load(sample_load_coord).r;
    let sample_ao = ao_input_texture.Load(sample_load_coord).r;
    let sample_normal = gbuffer_normal_roughness.Load(sample_load_coord).rgb * 2.0 - 1.0;

    var weight = gaussian_weight(f32(i), deviation);

    weight *= compute_edge_stopping_weight(
      depth, sample_depth, 1.0f, center_normal, sample_normal, 32.0f, ao, sample_ao, 10.0f);

    total_ao += weight * sample_ao;
    total_weight += weight;
  }

  let out_ao = total_ao / max(total_weight, 0.0001f);

  output_texture[texel_coord] = out_ao;
}
