#include "soul.slangh"
#include "render_nodes/dlss/dlss.shared.hlsl"

[[vk::push_constant]] DlssFallbackPC pc;

[numthreads(8, 8, 1)]
void cs_main(uint3 id : SV_DispatchThreadID)
{
  Texture2D color = pc.input_texture.get();
  RWTexture2D<float4> output = pc.output_texture.get();
  uint2 src, dst;
  color.GetDimensions(src.x, src.y);
  output.GetDimensions(dst.x, dst.y);
  if (any(id.xy >= dst)) return;
  const uint2 pixel = uint2((float2(id.xy) + 0.5) * src / dst);
  output[id.xy] = color.Load(int3(pixel, 0));
}
