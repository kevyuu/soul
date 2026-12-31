#include "soul.slangh"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/tone_map/tone_map.shared.hlsl"

vec3f32 aces_film(vec3f32 x)
{
  let a = 2.51f;
  let b = 0.03f;
  let c = 2.43f;
  let d = 0.59f;
  let e = 0.14f;
  return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0f, 1.0f);
}

vec3f32 reinhard(vec3f32 x)
{
  return x / (x + vec3f32(1, 1, 1));
}

[[vk::push_constant]] ToneMapPC push_constant;

[numthreads(WORK_GROUP_SIZE_X, WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  let texel_id = vec2i32(sv.global_id.xy);
  let load_id = vec3i32(texel_id, 0);

  var output = aces_film(push_constant.input_texture.get().Load(load_id).xyz);
  let gamma = 2.2;
  output                   = pow(output, 1.0f / gamma);
  push_constant.output_texture.get()[texel_id] = vec4f32(output, 1.0f);
}

// ------------------------------------------------------------------
