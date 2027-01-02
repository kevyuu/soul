#include "soul.slangh"
#include "render_nodes/dlss/dlss.shared.hlsl"
#include "scene.hlsl"

[[vk::push_constant]] DlssPC pc;

[numthreads(8, 8, 1)]
void cs_main(uint3 id : SV_DispatchThreadID)
{
  let packed = *pc.input_texture.get();
  var size : uint2;
  packed.GetDimensions(size.x, size.y);
  if (any(id.xy >= size)) return;

  let pixel = int3(id.xy, 0);
  let uv = (float2(id.xy) + 0.5f) / size;
  let mv =
    pc.gpu_scene.unjittered_motion(uv, pc.depth_texture.get().Load(pixel).x, packed.Load(pixel).xy);
  pc.output_texture.get()[id.xy] = all(isfinite(mv)) ? mv : 0;
}
