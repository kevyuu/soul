#include "soul.slangh"

#define WORK_GROUP_SIZE_X 16
#define WORK_GROUP_SIZE_Y 16

struct ComputePushConstant
{
    soulsl::RWTexture2DHandle<vec4f32> output_image;
    vec2u32 dimension;
    f32 t;
};
