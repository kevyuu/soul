#include "soul.slangh"
#include "compute_type.hlsl"

[[vk::push_constant]]
ComputePushConstant push_constant;

[numthreads(WORK_GROUP_SIZE_X, WORK_GROUP_SIZE_Y, 1)]
void cs_main(uint3 dispatch_thread_id : SV_DispatchThreadID)
{
    var value = float4(0.0, 0.0, 0.0, 1.0);
    let texel_coord = int2(dispatch_thread_id.xy);

    let speed = 100.0f;

    value.x = ((f32(texel_coord.x) + push_constant.t * speed) % push_constant.dimension.x) / push_constant.dimension.x;
    value.y = f32(texel_coord.y) / push_constant.dimension.y;

    push_constant.output_image.get()[texel_coord] = value;
}
