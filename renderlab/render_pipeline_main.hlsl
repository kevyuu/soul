#include "soul.slangh"
#include "render_pipeline.shared.hlsl"

#include "render_nodes/common/sv.hlsl"

[[vk::push_constant]] RenderPipelinePC push_constant;

vec3f32 aces_film(vec3f32 x)
{
  let a = 2.51f;
  let b = 0.03f;
  let c = 2.43f;
  let d = 0.59f;
  let e = 0.14f;
  return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0f, 1.0f);
}

[numthreads(WORK_GROUP_SIZE_X, WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  let texel_coord = vec2i32(sv.global_id.xy);
  let load_index = vec3u32(texel_coord, 0);

  let overlay_texture = *push_constant.overlay_texture.get();
  let out_texture = *push_constant.output_texture.get();

  let input_val = push_constant.input_texture.get().Load(load_index);
  var overlay_size : uint2;
  var output_size : uint2;
  overlay_texture.GetDimensions(overlay_size.x, overlay_size.y);
  out_texture.GetDimensions(output_size.x, output_size.y);
  let overlay_coord = uint2((float2(texel_coord) + 0.5) * overlay_size / output_size);
  let overlay_val = overlay_texture.Load(int3(overlay_coord, 0));

  var color : vec4f32;
  for (var channel_i = 0u; channel_i < 4; channel_i++)
  {
    switch (push_constant.value_options[channel_i])
    {
    case ValueOption::X:
    {
      color[channel_i] = input_val.x;
      break;
    }
    case ValueOption::Y:
    {
      color[channel_i] = input_val.y;
      break;
    }
    case ValueOption::Z:
    {
      color[channel_i] = input_val.z;
      break;
    }
    case ValueOption::W:
    {
      color[channel_i] = input_val.w;
      break;
    }
    case ValueOption::ONE:
    {
      color[channel_i] = 1.0f;
      break;
    }
    case ValueOption::ZERO:
    {
      color[channel_i] = 0.0f;
      break;
    }
    case ValueOption::COUNT:
    {
      color[channel_i] = 0.0f;
      break;
    }
    }
  }
  color.xyz = lerp(color.xyz, overlay_val.xyz, overlay_val.w);
  out_texture[texel_coord] = vec4f32(color.xyz, 1);
}
