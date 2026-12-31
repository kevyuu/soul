#include "soul.slangh"
#include "editor/outline.shared.hlsl"

[[vk::push_constant]] OutlinePC pc;

groupshared var mask : float[12][12];

[numthreads(8, 8, 1)]
void cs_main(uint2 group : SV_GroupID, uint2 local : SV_GroupThreadID, uint index : SV_GroupIndex)
{
  let selected = *pc.selection_depth.get();
  let scene = *pc.scene_depth.get();
  let overlay = *pc.overlay.get();
  let display_size = get_rw_texture_dimension(overlay);
  let depth_size = get_texture_dimension(selected);
  for (var i = index; i < 144; i += 64)
  {
    let offset = int2(i % 12, i / 12);
    let pixel = int2(group * 8) + offset - 2;
    let uv = (pixel + 0.5) / float2(display_size) + float2(pc.jitter_x, pc.jitter_y);
    let texel = int3(clamp(int2(uv * depth_size), 0, int2(depth_size) - 1), 0);
    let depth = selected.Load(texel).r;
    var alpha = 0.0f;
    if (depth < 1)
    {
      alpha = asuint(depth) <= asuint(scene.Load(texel).r) + 2u ? 1.0 : 0.35;
    }
    mask[offset.y][offset.x] = alpha;
  }
  GroupMemoryBarrierWithGroupSync();

  let pixel = group * 8 + local;
  if (any(pixel >= display_size))
    return;

  let center = int2(local) + 2;
  var alpha = 0.0f;
  if (mask[center.y][center.x] == 0)
  {
    [unroll] for (var y = -2; y <= 2; ++y)
    {
      [unroll] for (var x = -2; x <= 2; ++x)
      {
        if (x * x + y * y <= 5)
          alpha = max(alpha, mask[center.y + y][center.x + x]);
      }
    }
  }
  overlay[pixel] = float4(1.0, 0.52, 0.08, alpha);
}
