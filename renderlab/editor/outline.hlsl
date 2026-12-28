#include "editor/outline.shared.hlsl"

[[vk::push_constant]] OutlinePC pc;

// Each group shares eight by eight display pixels plus a two-pixel border.
groupshared float mask[12][12];

[numthreads(8, 8, 1)]
void cs_main(uint2 group : SV_GroupID, uint2 local : SV_GroupThreadID, uint index : SV_GroupIndex)
{
  Texture2D selected = get_texture_2d(pc.selection_depth);
  Texture2D scene = get_texture_2d(pc.scene_depth);
  RWTexture2D<float4> overlay = get_rw_texture_2d_vec4f32(pc.overlay);
  uint2 display_size = get_rw_texture_dimension(overlay);
  uint2 depth_size = get_texture_dimension(selected);
  for (uint i = index; i < 144; i += 64)
  {
    int2 offset = int2(i % 12, i / 12);
    int2 pixel = int2(group * 8) + offset - 2;
    float2 uv = (pixel + 0.5) / float2(display_size) + float2(pc.jitter_x, pc.jitter_y);
    int3 texel = int3(clamp(int2(uv * depth_size), 0, int2(depth_size) - 1), 0);
    float depth = selected.Load(texel).r;
    float alpha = 0;
    if (depth < 1)
    {
      // Allow two representable depth steps for rasterization roundoff.
      alpha = asuint(depth) <= asuint(scene.Load(texel).r) + 2u ? 1.0 : 0.35;
    }
    mask[offset.y][offset.x] = alpha;
  }
  GroupMemoryBarrierWithGroupSync();

  uint2 pixel = group * 8 + local;
  if (any(pixel >= display_size))
    return;

  int2 center = int2(local) + 2;
  float alpha = 0;
  if (mask[center.y][center.x] == 0)
  {
    // Dilate only outside the silhouette. Visible edges win at occlusion transitions.
    [unroll] for (int y = -2; y <= 2; ++y)
    {
      [unroll] for (int x = -2; x <= 2; ++x)
      {
        if (x * x + y * y <= 5)
          alpha = max(alpha, mask[center.y + y][center.x + x]);
      }
    }
  }
  overlay[pixel] = float4(1.0, 0.52, 0.08, alpha);
}
