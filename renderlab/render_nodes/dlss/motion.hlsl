#include "soul.slangh"
#include "render_nodes/dlss/dlss.shared.hlsl"
#include "scene.hlsl"

[[vk::push_constant]] DlssPC pc;

[numthreads(8, 8, 1)]
void cs_main(uint3 id : SV_DispatchThreadID)
{
  Texture2D packed = get_texture_2d(pc.input_texture);
  RWTexture2D<float2> motion = get_rw_texture_2d_vec2f32(pc.output_texture);
  uint2 size;
  packed.GetDimensions(size.x, size.y);
  if (any(id.xy >= size)) return;

  const GPUScene scene = get_buffer<GPUScene>(pc.gpu_scene_buffer, 0);
  Texture2D depth = get_texture_2d(pc.depth_texture);
  const int3 pixel = int3(id.xy, 0);
  const float2 uv = (float2(id.xy) + 0.5f) / size;
  const float2 mv = scene.unjittered_motion(uv, depth.Load(pixel).x, packed.Load(pixel).xy);
  motion[id.xy] = all(isfinite(mv)) ? mv : 0;
}
