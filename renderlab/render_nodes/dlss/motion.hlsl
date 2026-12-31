#include "soul.slangh"
#include "render_nodes/dlss/dlss.shared.hlsl"
#include "scene.hlsl"

[[vk::push_constant]] DlssPC pc;

[numthreads(8, 8, 1)]
void cs_main(uint3 id : SV_DispatchThreadID)
{
  Texture2D packed = pc.input_texture.get();
  RWTexture2D<float2> motion = pc.output_texture.get();
  uint2 size;
  packed.GetDimensions(size.x, size.y);
  if (any(id.xy >= size)) return;

  const GPUScene scene = pc.gpu_scene[0];
  Texture2D depth = pc.depth_texture.get();
  const int3 pixel = int3(id.xy, 0);
  const float2 uv = (float2(id.xy) + 0.5f) / size;
  const float2 mv = scene.unjittered_motion(uv, depth.Load(pixel).x, packed.Load(pixel).xy);
  motion[id.xy] = all(isfinite(mv)) ? mv : 0;
}
