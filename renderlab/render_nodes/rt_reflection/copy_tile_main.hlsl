#include "soul.slangh"
#include "render_nodes/common/sv.hlsl"
#include "render_nodes/rt_reflection/rt_reflection.shared.hlsl"

[[vk::push_constant]] CopyTilePC push_constant;

[numthreads(COPY_TILE_WORK_GROUP_SIZE_X, COPY_TILE_WORK_GROUP_SIZE_Y, 1)] //
  void
  cs_main(ComputeSV sv)
{
  let coord = push_constant.copy_coords_buffer[sv.group_id.x] + vec2u32(sv.local_id.xy);
  push_constant.output_texture.get()[coord] =
    push_constant.input_texture.get().Load(vec3i32(coord, 0));
}

// ------------------------------------------------------------------
