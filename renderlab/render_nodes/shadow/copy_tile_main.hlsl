#include "soul.slangh"
#include "render_nodes/shadow/shadow_type.hlsl"
#include "render_nodes/common/sv.hlsl"


[[vk::push_constant]] CopyTilePC push_constant;

[numthreads(COPY_TILE_WORK_GROUP_SIZE_X, COPY_TILE_WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  RWTexture2D<vec2f32> output = push_constant.output_texture.get();

  vec2u32 coord = push_constant.copy_coords_buffer[sv.group_id.x] + vec2u32(sv.local_id.xy);

  output[coord] = vec2f32(0.0, 0.0);
}

// ------------------------------------------------------------------
