#include "soul.slangh"
#include "render_nodes/dlss/dlss.shared.hlsl"

[[vk::push_constant]] DlssPC pc;

[numthreads(8, 8, 1)]
void cs_main(uint3 id : SV_DispatchThreadID)
{
  Texture2D color = get_texture_2d(pc.input_texture);
  RWTexture2D<float4> output = get_rw_texture_2d_vec4f32(pc.output_texture);
  uint2 src, dst;
  color.GetDimensions(src.x, src.y);
  output.GetDimensions(dst.x, dst.y);
  if (any(id.xy >= dst)) return;
  const uint2 pixel = uint2((float2(id.xy) + 0.5) * src / dst);
  output[id.xy] = color.Load(int3(pixel, 0));
}
