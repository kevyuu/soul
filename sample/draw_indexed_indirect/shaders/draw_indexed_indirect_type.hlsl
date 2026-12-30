#include "soul.slangh"

struct RasterPushConstant
{
  soulsl::DescriptorID gpu_scene_id;
  soulsl::DescriptorID sampler_id;
};
